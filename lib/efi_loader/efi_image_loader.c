// SPDX-License-Identifier: GPL-2.0+
/*
 *  EFI image loader
 *
 *  based partly on wine code
 *
 *  Copyright (c) 2016 Alexander Graf
 */

#define LOG_CATEGORY LOGC_EFI

#include <cpu_func.h>
#include <efi_loader.h>
#include <log.h>
#include <malloc.h>
#include <mapmem.h>
#include <pe.h>
#include <sort.h>
#include <crypto/mscode.h>
#include <crypto/pkcs7_parser.h>
#include <linux/err.h>
#include <linux/log2.h>

const efi_guid_t efi_global_variable_guid = EFI_GLOBAL_VARIABLE_GUID;
const efi_guid_t efi_guid_device_path = EFI_DEVICE_PATH_PROTOCOL_GUID;
const efi_guid_t efi_guid_loaded_image = EFI_LOADED_IMAGE_PROTOCOL_GUID;
const efi_guid_t efi_guid_loaded_image_device_path =
		EFI_LOADED_IMAGE_DEVICE_PATH_PROTOCOL_GUID;
const efi_guid_t efi_simple_file_system_protocol_guid =
		EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
const efi_guid_t efi_file_info_guid = EFI_FILE_INFO_GUID;

static int machines[] = {
#if defined(__aarch64__)
	IMAGE_FILE_MACHINE_ARM64,
#elif defined(__arm__)
	IMAGE_FILE_MACHINE_ARM,
	IMAGE_FILE_MACHINE_THUMB,
	IMAGE_FILE_MACHINE_ARMNT,
#endif

#if defined(__x86_64__)
	IMAGE_FILE_MACHINE_AMD64,
#elif defined(__i386__)
	IMAGE_FILE_MACHINE_I386,
#endif

#if defined(__riscv) && (__riscv_xlen == 32)
	IMAGE_FILE_MACHINE_RISCV32,
#endif

#if defined(__riscv) && (__riscv_xlen == 64)
	IMAGE_FILE_MACHINE_RISCV64,
#endif
	0 };

/**
 * efi_print_image_info() - print information about a loaded image
 *
 * If the program counter is located within the image the offset to the base
 * address is shown.
 *
 * @obj:	EFI object
 * @image:	loaded image
 * @pc:		program counter (use NULL to suppress offset output)
 * Return:	status code
 */
static efi_status_t efi_print_image_info(struct efi_loaded_image_obj *obj,
					 struct efi_loaded_image *image,
					 void *pc)
{
	printf("UEFI image");
	printf(" [0x%p:0x%p]",
	       image->image_base, image->image_base + image->image_size - 1);
	if (pc && pc >= image->image_base &&
	    pc < image->image_base + image->image_size)
		printf(" pc=0x%zx", pc - image->image_base);
	if (image->file_path)
		printf(" '%pD'", image->file_path);
	printf("\n");
	return EFI_SUCCESS;
}

/**
 * efi_print_image_infos() - print information about all loaded images
 *
 * @pc:		program counter (use NULL to suppress offset output)
 */
void efi_print_image_infos(void *pc)
{
	struct efi_object *efiobj;
	struct efi_handler *handler;

	list_for_each_entry(efiobj, &efi_obj_list, link) {
		list_for_each_entry(handler, &efiobj->protocols, link) {
			if (!guidcmp(&handler->guid, &efi_guid_loaded_image)) {
				efi_print_image_info(
					(struct efi_loaded_image_obj *)efiobj,
					handler->protocol_interface, pc);
			}
		}
	}
}

/**
 * efi_loader_relocate() - relocate UEFI binary
 *
 * @rel:		pointer to the relocation table
 * @rel_size:		size of the relocation table in bytes
 * @efi_reloc:		actual load address of the image
 * @pref_address:	preferred load address of the image
 * @virt_size:		virtual image size as provided in the PE-COFF header
 * Return:		status code
 */
static efi_status_t efi_loader_relocate(const IMAGE_BASE_RELOCATION *rel,
					unsigned long rel_size, void *efi_reloc,
					unsigned long pref_address,
					unsigned long virt_size)
{
	unsigned long delta = (unsigned long)efi_reloc - pref_address;
	unsigned long rel_off = (const char *)rel - (const char *)efi_reloc;
	const IMAGE_BASE_RELOCATION *end;
	int i;

	/* The relocation table must lie within the image */
	if (rel_size &&
	    (rel_off > virt_size || rel_size > virt_size - rel_off)) {
		log_debug("Relocation table exceeds image size\n");
		return EFI_LOAD_ERROR;
	}

	if (delta == 0)
		return EFI_SUCCESS;

	end = (const IMAGE_BASE_RELOCATION *)((const char *)rel + rel_size);
	while (rel + 1 < end) {
		const uint16_t *relocs = (const uint16_t *)(rel + 1);

		/* Each block must start on a 32-bit boundary */
		if (!IS_ALIGNED((uintptr_t)rel, sizeof(uint32_t))) {
			log_debug("Relocation block not 32-bit aligned\n");
			return EFI_LOAD_ERROR;
		}
		/* Relocation block cannot be shorter than its header */
		if (rel->SizeOfBlock < sizeof(*rel)) {
			log_debug("Relocation block too small: %u\n",
				rel->SizeOfBlock);
			return EFI_LOAD_ERROR;
		}
		/* All relocation entries must be inside the .reloc section */
		if ((const char *)rel + rel->SizeOfBlock > (const char *)end) {
			log_debug("Relocation block exceeds relocation data\n");
			return EFI_LOAD_ERROR;
		}
		/*
		 * Relocations must be within the virtual address range.
		 * This also ensures that there is no overflow in the
		 * entry_offset check below.
		 */
		if (rel->VirtualAddress > virt_size) {
			log_debug("relocation address out of bounds\n");
			return EFI_LOAD_ERROR;
		}

		i = (rel->SizeOfBlock - sizeof(*rel)) / sizeof(uint16_t);
		while (i--) {
			uint32_t entry_offset = *relocs & 0xfff;
			unsigned long offset;
			int type = *relocs >> EFI_PAGE_SHIFT;
			uint64_t *x64;
			uint32_t *x32;
			uint16_t *x16;

			/*
			 * Relocation address must be within virtual address
			 * range.
			 */
			if (entry_offset > virt_size - rel->VirtualAddress) {
				log_debug("relocation address out of bounds\n");
				return EFI_LOAD_ERROR;
			}

			offset = rel->VirtualAddress + entry_offset;
			x64 = efi_reloc + offset;
			x32 = efi_reloc + offset;
			x16 = efi_reloc + offset;

			switch (type) {
			case IMAGE_REL_BASED_ABSOLUTE:
				break;
			case IMAGE_REL_BASED_HIGH:
				if (sizeof(uint16_t) > virt_size - offset) {
					log_debug("relocation address out of bounds\n");
					return EFI_LOAD_ERROR;
				}
				*x16 += ((uint32_t)delta) >> 16;
				break;
			case IMAGE_REL_BASED_LOW:
				if (sizeof(uint16_t) > virt_size - offset) {
					log_debug("relocation address out of bounds\n");
					return EFI_LOAD_ERROR;
				}
				*x16 += (uint16_t)delta;
				break;
			case IMAGE_REL_BASED_HIGHLOW:
				if (sizeof(uint32_t) > virt_size - offset) {
					log_debug("relocation address out of bounds\n");
					return EFI_LOAD_ERROR;
				}
				*x32 += (uint32_t)delta;
				break;
			case IMAGE_REL_BASED_DIR64:
				if (sizeof(uint64_t) > virt_size - offset) {
					log_debug("relocation address out of bounds\n");
					return EFI_LOAD_ERROR;
				}
				*x64 += (uint64_t)delta;
				break;
#ifdef __riscv
			case IMAGE_REL_BASED_RISCV_HI20:
				if (sizeof(uint32_t) > virt_size - offset) {
					log_debug("relocation address out of bounds\n");
					return EFI_LOAD_ERROR;
				}
				*x32 = ((*x32 & 0xfffff000) + (uint32_t)delta) |
					(*x32 & 0x00000fff);
				break;
			case IMAGE_REL_BASED_RISCV_LOW12I:
			case IMAGE_REL_BASED_RISCV_LOW12S:
				/* We know that we're 4k aligned */
				if (delta & 0xfff) {
					EFI_PRINT("Unsupported reloc offset\n");
					return EFI_LOAD_ERROR;
				}
				break;
#endif
			default:
				EFI_PRINT("Unknown Relocation off %lx type %x\n",
					  offset, type);
				return EFI_LOAD_ERROR;
			}
			relocs++;
		}
		rel = (const IMAGE_BASE_RELOCATION *)relocs;
	}
	return EFI_SUCCESS;
}

/**
 * efi_set_code_and_data_type() - determine the memory types to be used for code
 *				  and data.
 *
 * @loaded_image_info:	image descriptor
 * @image_type:		field Subsystem of the optional header for
 *			Windows specific field
 * Return:		status code, EFI_UNSUPPORTED if @image_type is not
 *			one of the UEFI image types
 */
static efi_status_t efi_set_code_and_data_type(
			struct efi_loaded_image *loaded_image_info,
			uint16_t image_type)
{
	switch (image_type) {
	case IMAGE_SUBSYSTEM_EFI_APPLICATION:
		loaded_image_info->image_code_type = EFI_LOADER_CODE;
		loaded_image_info->image_data_type = EFI_LOADER_DATA;
		break;
	case IMAGE_SUBSYSTEM_EFI_BOOT_SERVICE_DRIVER:
		loaded_image_info->image_code_type = EFI_BOOT_SERVICES_CODE;
		loaded_image_info->image_data_type = EFI_BOOT_SERVICES_DATA;
		break;
	case IMAGE_SUBSYSTEM_EFI_RUNTIME_DRIVER:
		loaded_image_info->image_code_type = EFI_RUNTIME_SERVICES_CODE;
		loaded_image_info->image_data_type = EFI_RUNTIME_SERVICES_DATA;
		break;
	default:
		EFI_PRINT("invalid image type: %u\n", image_type);
		return EFI_UNSUPPORTED;
	}

	return EFI_SUCCESS;
}

/**
 * efi_image_region_add() - add an entry of region
 * @regs:	Pointer to array of regions
 * @start:	Start address of region (included)
 * @end:	End address of region (excluded)
 * @nocheck:	flag against overlapped regions
 *
 * Take one entry of region \[@start, @end\[ and insert it into the list.
 *
 * * If @nocheck is false, the list will be sorted ascending by address.
 *   Overlapping entries will not be allowed.
 *
 * * If @nocheck is true, the list will be sorted ascending by sequence
 *   of adding the entries. Overlapping is allowed.
 *
 * Return:	status code
 */
efi_status_t efi_image_region_add(struct efi_image_regions *regs,
				  const void *start, const void *end,
				  int nocheck)
{
	struct image_region *reg;
	int i, j;

	if (regs->num >= regs->max) {
		EFI_PRINT("no more room for regions\n");
		return EFI_OUT_OF_RESOURCES;
	}

	if (end < start)
		return EFI_INVALID_PARAMETER;

	for (i = 0; i < regs->num; i++) {
		reg = &regs->reg[i];
		if (nocheck)
			continue;

		/* new data after registered region */
		if (start >= reg->data + reg->size)
			continue;

		/* new data preceding registered region */
		if (end <= reg->data) {
			for (j = regs->num - 1; j >= i; j--)
				memcpy(&regs->reg[j + 1], &regs->reg[j],
				       sizeof(*reg));
			break;
		}

		/* new data overlapping registered region */
		EFI_PRINT("new region already part of another\n");
		return EFI_INVALID_PARAMETER;
	}

	reg = &regs->reg[i];
	reg->data = start;
	reg->size = end - start;
	regs->num++;

	return EFI_SUCCESS;
}

/**
 * cmp_pe_section() - compare virtual addresses of two PE image sections
 * @arg1:	pointer to pointer to first section header
 * @arg2:	pointer to pointer to second section header
 *
 * Compare the virtual addresses of two sections of an portable executable.
 * The arguments are defined as const void * to allow usage with qsort().
 *
 * Return:	-1 if the virtual address of arg1 is less than that of arg2,
 *		0 if the virtual addresses are equal, 1 if the virtual address
 *		of arg1 is greater than that of arg2.
 */
static int cmp_pe_section(const void *arg1, const void *arg2)
{
	const IMAGE_SECTION_HEADER *section1, *section2;

	section1 = *((const IMAGE_SECTION_HEADER **)arg1);
	section2 = *((const IMAGE_SECTION_HEADER **)arg2);

	if (section1->VirtualAddress < section2->VirtualAddress)
		return -1;
	else if (section1->VirtualAddress == section2->VirtualAddress)
		return 0;
	else
		return 1;
}

/**
 * efi_prepare_aligned_image() - prepare 8-byte aligned image
 * @efi:		pointer to the EFI binary
 * @efi_size:		size of @efi binary
 *
 * If @efi is not 8-byte aligned, this function newly allocates
 * the image buffer.
 *
 * Return:	valid pointer to a image, return NULL if allocation fails.
 */
void *efi_prepare_aligned_image(void *efi, u64 *efi_size)
{
	size_t new_efi_size;
	void *new_efi;

	/*
	 * Size must be 8-byte aligned and the trailing bytes must be
	 * zero'ed. Otherwise hash value may be incorrect.
	 */
	if (!IS_ALIGNED(*efi_size, 8)) {
		new_efi_size = ALIGN(*efi_size, 8);
		new_efi = calloc(new_efi_size, 1);
		if (!new_efi)
			return NULL;
		memcpy(new_efi, efi, *efi_size);
		*efi_size = new_efi_size;
		return new_efi;
	} else {
		return efi;
	}
}

/**
 * pe_range_ok() - check that a range lies within the image
 * @image_size:	size of the image
 * @off:	offset of the range from the start of the image
 * @len:	length of the range
 *
 * The range must start inside the image, so an empty range at the end of
 * the image is refused too.
 *
 * Return:	true if @off < @image_size and @off + @len <= @image_size
 */
static bool pe_range_ok(size_t image_size, size_t off, size_t len)
{
	return off < image_size && len <= image_size - off;
}

/**
 * efi_image_region_add_checked() - add a region of an image
 * @regs:	pointer to array of regions
 * @efi:	pointer to the image
 * @image_size:	size of the image
 * @off:	offset of the region in the image
 * @len:	length of the region
 * @nocheck:	flag against overlapped regions
 *
 * Add the region [@off, @off + @len[ of the image to @regs if it lies
 * within the image.
 *
 * Return:	status code
 */
static efi_status_t efi_image_region_add_checked(struct efi_image_regions *regs,
						 const void *efi,
						 size_t image_size,
						 size_t off, size_t len,
						 int nocheck)
{
	if (!pe_range_ok(image_size, off, len))
		return EFI_INVALID_PARAMETER;

	return efi_image_region_add(regs, efi + off, efi + off + len, nocheck);
}

/**
 * efi_image_parse() - parse a PE image
 * @efi:	Pointer to image
 * @len:	Size of @efi
 * @regp:	Pointer to a list of regions
 * @auth:	Pointer to a pointer to authentication data in PE
 * @auth_len:	Size of @auth
 *
 * Parse image binary in PE32(+) format. Each offset and size taken from the
 * image is checked against @len before it is used.
 * On success, an address of authentication data in @efi and its size will
 * be returned in @auth and @auth_len, respectively.
 *
 * Return:	true on success, false on error
 */
bool efi_image_parse(void *efi, size_t len, struct efi_image_regions **regp,
		     WIN_CERTIFICATE **auth, size_t *auth_len)
{
	struct efi_image_regions *regs = NULL;
	IMAGE_NT_HEADERS32 *nt;
	IMAGE_SECTION_HEADER *sections, **sorted = NULL;
	int num_regions, num_sections, i;
	int ctidx = IMAGE_DIRECTORY_ENTRY_SECURITY;
	u32 align, authsz, authoff, header_size, num_dirs;
	size_t bytes_hashed, opt_off, opt_size, dirs_start;
	size_t csum_off, subsys_off, dir_off, dir_end;
	size_t sections_off, sections_size;

	authoff = 0;
	authsz = 0;

	/*
	 * efi_check_pe() checks the DOS and PE signatures and that the image
	 * is large enough to hold a 64bit NT header, which is longer than a
	 * 32bit one. Every optional header field and data directory entry
	 * read below therefore lies within the image.
	 */
	if (efi_check_pe(efi, len, (void **)&nt) != EFI_SUCCESS)
		return false;
	opt_off = (u8 *)&nt->OptionalHeader - (u8 *)efi;
	opt_size = nt->FileHeader.SizeOfOptionalHeader;

	if (nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
		IMAGE_NT_HEADERS64 *nt64 = (void *)nt;
		IMAGE_OPTIONAL_HEADER64 *opt = &nt64->OptionalHeader;

		dirs_start = offsetof(IMAGE_OPTIONAL_HEADER64, DataDirectory);
		csum_off = opt_off + offsetof(IMAGE_OPTIONAL_HEADER64,
					      CheckSum);
		subsys_off = opt_off + offsetof(IMAGE_OPTIONAL_HEADER64,
						Subsystem);
		dir_off = opt_off + offsetof(IMAGE_OPTIONAL_HEADER64,
					     DataDirectory[ctidx]);
		header_size = opt->SizeOfHeaders;
		align = opt->FileAlignment;
		num_dirs = opt->NumberOfRvaAndSizes;
		if (num_dirs > ctidx) {
			authoff = opt->DataDirectory[ctidx].VirtualAddress;
			authsz = opt->DataDirectory[ctidx].Size;
		}
	} else if (nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
		IMAGE_OPTIONAL_HEADER32 *opt = &nt->OptionalHeader;

		dirs_start = offsetof(IMAGE_OPTIONAL_HEADER32, DataDirectory);
		csum_off = opt_off + offsetof(IMAGE_OPTIONAL_HEADER32,
					      CheckSum);
		subsys_off = opt_off + offsetof(IMAGE_OPTIONAL_HEADER32,
						Subsystem);
		dir_off = opt_off + offsetof(IMAGE_OPTIONAL_HEADER32,
					     DataDirectory[ctidx]);
		header_size = opt->SizeOfHeaders;
		align = opt->FileAlignment;
		num_dirs = opt->NumberOfRvaAndSizes;
		if (num_dirs > ctidx) {
			authoff = opt->DataDirectory[ctidx].VirtualAddress;
			authsz = opt->DataDirectory[ctidx].Size;
		}
	} else {
		EFI_PRINT("Invalid optional header magic %x\n",
			  nt->OptionalHeader.Magic);
		return false;
	}
	dir_end = dir_off + sizeof(IMAGE_DATA_DIRECTORY);

	/*
	 * The optional header must hold exactly the data directories it
	 * declares, at most 16, as EDK2 and shim require. The section table
	 * follows the optional header; it and the whole header area
	 * (SizeOfHeaders) must lie within the image, as must the certificate
	 * table.
	 */
	num_sections = nt->FileHeader.NumberOfSections;
	sections_off = opt_off + opt_size;
	sections_size = (size_t)num_sections * sizeof(IMAGE_SECTION_HEADER);
	if (num_dirs > IMAGE_NUMBEROF_DIRECTORY_ENTRIES ||
	    opt_size != dirs_start + num_dirs * sizeof(IMAGE_DATA_DIRECTORY) ||
	    !pe_range_ok(len, sections_off, sections_size) ||
	    !pe_range_ok(len, 0, header_size) ||
	    header_size < sections_off + sections_size) {
		EFI_PRINT("Invalid PE headers\n");
		return false;
	}
	if (authsz && !pe_range_ok(len, authoff, authsz)) {
		EFI_PRINT("Size for auth too large: %u\n", authsz);
		return false;
	}

	/* PECOFF requires the file alignment to be a power of two */
	if (!is_power_of_2(align)) {
		EFI_PRINT("Invalid file alignment %u\n", align);
		return false;
	}

	/*
	 * Count maximum number of regions to be digested: three for the
	 * header, one for each section and one for extra data.
	 * We don't have to have an exact number here.
	 * See efi_image_region_add()'s in parsing below.
	 */
	num_regions = 4 + num_sections;

	regs = calloc(sizeof(*regs) + sizeof(struct image_region) * num_regions,
		      1);
	if (!regs)
		goto err;
	regs->max = num_regions;

	/*
	 * Collect data regions for hash calculation
	 * 1. File headers
	 */
	/* Skip CheckSum */
	if (efi_image_region_add_checked(regs, efi, len, 0, csum_off, 0))
		goto err;
	if (num_dirs <= ctidx) {
		if (efi_image_region_add_checked(regs, efi, len, subsys_off,
						 header_size - subsys_off, 0))
			goto err;
	} else {
		/* Skip Certificates Table */
		if (efi_image_region_add_checked(regs, efi, len, subsys_off,
						 dir_off - subsys_off, 0))
			goto err;
		if (efi_image_region_add_checked(regs, efi, len, dir_end,
						 header_size - dir_end, 0))
			goto err;
	}

	bytes_hashed = header_size;

	/* 2. Sections */
	sections = (void *)((uint8_t *)efi + sections_off);
	sorted = calloc(sizeof(IMAGE_SECTION_HEADER *), num_sections);
	if (!sorted) {
		EFI_PRINT("Out of memory\n");
		goto err;
	}

	/*
	 * Make sure the section list is in ascending order.
	 */
	for (i = 0; i < num_sections; i++)
		sorted[i] = &sections[i];
	qsort(sorted, num_sections, sizeof(sorted[0]), cmp_pe_section);

	for (i = 0; i < num_sections; i++) {
		size_t size;

		if (!sorted[i]->SizeOfRawData)
			continue;

		if (!pe_range_ok(len, sorted[i]->PointerToRawData,
				 sorted[i]->SizeOfRawData)) {
			EFI_PRINT("Invalid section %d\n", i);
			goto err;
		}
		/*
		 * The padding to the file alignment ends with the image. Round
		 * up in 64 bits, where the sum of two u32 cannot wrap around.
		 */
		size = min_t(u64, ALIGN((u64)sorted[i]->SizeOfRawData, align),
			     len - sorted[i]->PointerToRawData);
		if (efi_image_region_add_checked(regs, efi, len,
						 sorted[i]->PointerToRawData,
						 size, 0)) {
			EFI_PRINT("Invalid section %d\n", i);
			goto err;
		}
		log_debug("section[%d](%s): raw: 0x%x-0x%zx, virt: %x-%x\n",
			  i, sorted[i]->Name,
			  sorted[i]->PointerToRawData,
			  sorted[i]->PointerToRawData + size,
			  sorted[i]->VirtualAddress,
			  sorted[i]->VirtualAddress
			    + sorted[i]->Misc.VirtualSize);

		bytes_hashed += size;
	}
	free(sorted);
	sorted = NULL;

	/*
	 * 3. Extra data excluding Certificates Table
	 *
	 * As in Authenticode, the extra data starts after SizeOfHeaders plus
	 * the sizes of all sections. If the sections leave a gap in the file,
	 * it overlaps the last section: add it without the overlap check.
	 */
	if (bytes_hashed < len && authsz < len - bytes_hashed) {
		log_debug("extra data for hash: %zu\n",
			  len - (bytes_hashed + authsz));
		if (efi_image_region_add_checked(regs, efi, len, bytes_hashed,
						 len - bytes_hashed - authsz,
						 1))
			goto err;
	}

	/* Return Certificates Table */
	if (authsz) {
		if (authsz < sizeof(**auth)) {
			EFI_PRINT("Size for auth too small: %u < %zu\n",
				  authsz, sizeof(**auth));
			goto err;
		}
		*auth = efi + authoff;
		*auth_len = authsz;
		log_debug("WIN_CERTIFICATE: 0x%x, size: 0x%x\n", authoff,
			  authsz);
	} else {
		*auth = NULL;
		*auth_len = 0;
	}

	*regp = regs;

	return true;

err:
	free(sorted);
	free(regs);

	return false;
}

#ifdef CONFIG_EFI_SECURE_BOOT
/**
 * efi_image_verify_digest - verify image's message digest
 * @regs:	Array of memory regions to digest
 * @msg:	Signature in pkcs7 structure
 *
 * @regs contains all the data in a PE image to digest. Calculate
 * a hash value based on @regs and compare it with a messaged digest
 * in the content (SpcPeImageData) of @msg's contentInfo.
 *
 * Return:	true if verified, false if not
 */
static bool efi_image_verify_digest(struct efi_image_regions *regs,
				    struct pkcs7_message *msg)
{
	struct pefile_context ctx;
	void *hash;
	int hash_len, ret;

	const void *data;
	size_t data_len;
	size_t asn1hdrlen;

	/* get pkcs7's contentInfo */
	ret = pkcs7_get_content_data(msg, &data, &data_len, &asn1hdrlen);
	if (ret < 0 || !data)
		return false;

	/* parse data and retrieve a message digest into ctx */
	ret = mscode_parse(&ctx, data, data_len, asn1hdrlen);
	if (ret < 0)
		return false;

	/* calculate a hash value of PE image */
	hash = NULL;
	if (!efi_hash_regions(regs->reg, regs->num, &hash, ctx.digest_algo,
			      &hash_len))
		return false;

	/* match the digest */
	if (ctx.digest_len != hash_len || memcmp(ctx.digest, hash, hash_len))
		return false;

	return true;
}

/**
 * efi_image_authenticate() - verify a signature of signed image
 * @efi:	Pointer to image
 * @efi_size:	Size of @efi
 *
 * A signed image should have its signature stored in a table of its PE header.
 * So if an image is signed and only if if its signature is verified using
 * signature databases, an image is authenticated.
 * If an image is not signed, its validity is checked by using
 * efi_image_unsigned_authenticated().
 * TODO:
 * When AuditMode==0, if the image's signature is not found in
 * the authorized database, or is found in the forbidden database,
 * the image will not be started and instead, information about it
 * will be placed in this table.
 * When AuditMode==1, an EFI_IMAGE_EXECUTION_INFO element is created
 * in the EFI_IMAGE_EXECUTION_INFO_TABLE for every certificate found
 * in the certificate table of every image that is validated.
 *
 * Return:	true if authenticated, false if not
 */
static bool efi_image_authenticate(void *efi, size_t efi_size)
{
	struct efi_image_regions *regs = NULL;
	WIN_CERTIFICATE *wincerts = NULL, *wincert;
	size_t wincerts_len;
	struct pkcs7_message *msg = NULL;
	struct efi_signature_store *db = NULL, *dbx = NULL;
	void *new_efi = NULL;
	u8 *auth, *wincerts_end;
	u64 new_efi_size = efi_size;
	size_t auth_size;
	bool ret = false;

	log_debug("%s: Enter, %d\n", __func__, ret);

	if (!efi_secure_boot_enabled())
		return true;

	new_efi = efi_prepare_aligned_image(efi, &new_efi_size);
	if (!new_efi)
		return false;

	if (!efi_image_parse(new_efi, new_efi_size, &regs, &wincerts,
			     &wincerts_len)) {
		EFI_PRINT("Parsing PE executable image failed\n");
		goto out;
	}

	/*
	 * verify signature using db and dbx
	 */
	db = efi_sigstore_parse_sigdb(u"db");
	if (!db) {
		EFI_PRINT("Getting signature database(db) failed\n");
		goto out;
	}

	dbx = efi_sigstore_parse_sigdb(u"dbx");
	if (!dbx) {
		EFI_PRINT("Getting signature database(dbx) failed\n");
		goto out;
	}

	if (efi_signature_lookup_digest(regs, dbx, true)) {
		log_debug("Image's digest was found in \"dbx\"\n");
		goto out;
	}

	/*
	 * go through WIN_CERTIFICATE list
	 * NOTE:
	 * We may have multiple signatures either as WIN_CERTIFICATE's
	 * in PE header, or as pkcs7 SignerInfo's in SignedData.
	 * So the verification policy here is:
	 *   - Success if, at least, one of signatures is verified
	 *   - unless signature is rejected explicitly with its digest.
	 */

	for (wincert = wincerts, wincerts_end = (u8 *)wincerts + wincerts_len;
	     (u8 *)wincert < wincerts_end;
	     wincert = (WIN_CERTIFICATE *)
			((u8 *)wincert + ALIGN((size_t)wincert->dwLength, 8))) {
		size_t remaining = wincerts_end - (u8 *)wincert;

		if (sizeof(*wincert) >= remaining)
			break;

		/*
		 * dwLength includes the WIN_CERTIFICATE header. A certificate
		 * must hold a signature after its header and end within the
		 * certificate table. Reject an image with a corrupted
		 * certificate table: a dwLength of 0 would not advance the
		 * walk, and one past the end of the table would make the
		 * signature run past it.
		 */
		if (wincert->dwLength <= sizeof(*wincert) ||
		    wincert->dwLength > remaining) {
			EFI_PRINT("Invalid certificate length: %u\n",
				  wincert->dwLength);
			ret = false;
			goto out;
		}

		log_debug("WIN_CERTIFICATE_TYPE: 0x%x\n",
			  wincert->wCertificateType);

		auth = (u8 *)wincert + sizeof(*wincert);
		auth_size = wincert->dwLength - sizeof(*wincert);
		if (wincert->wCertificateType == WIN_CERT_TYPE_EFI_GUID) {
			if (auth + sizeof(efi_guid_t) >= wincerts_end)
				break;

			if (auth_size <= sizeof(efi_guid_t)) {
				log_debug("dwLength too small: %u < %zu\n",
					  wincert->dwLength, sizeof(*wincert));
				continue;
			}
			if (guidcmp(auth, &efi_guid_cert_type_pkcs7)) {
				log_debug("Certificate type not supported: %pUs\n",
					  auth);
				ret = false;
				goto out;
			}

			auth += sizeof(efi_guid_t);
			auth_size -= sizeof(efi_guid_t);
		} else if (wincert->wCertificateType
				!= WIN_CERT_TYPE_PKCS_SIGNED_DATA) {
			log_debug("Certificate type not supported\n");
			ret = false;
			goto out;
		}

		msg = pkcs7_parse_message(auth, auth_size);
		if (IS_ERR(msg)) {
			EFI_PRINT("Parsing image's signature failed\n");
			msg = NULL;
			continue;
		}

		/*
		 * verify signatures in pkcs7's signedInfos which are
		 * to authenticate the integrity of pkcs7's contentInfo.
		 *
		 * NOTE:
		 * UEFI specification defines two signature types possible
		 * in signature database:
		 * a. x509 certificate, where a signature in image is
		 *    a message digest encrypted by RSA public key
		 *    (EFI_CERT_X509_GUID)
		 * b. bare hash value of message digest
		 *    (EFI_CERT_SHAxxx_GUID)
		 *
		 * efi_signature_verify() handles case (a), while
		 * efi_signature_lookup_digest() handles case (b).
		 *
		 * There is a third type:
		 * c. message digest of a certificate
		 *    (EFI_CERT_X509_SHAAxxx_GUID)
		 * This type of signature is used only in revocation list
		 * (dbx) and handled as part of efi_signatgure_verify().
		 */
		/* try black-list first */
		if (efi_signature_verify_one(regs, msg, dbx)) {
			ret = false;
			log_debug("Signature was rejected by \"dbx\"\n");
			goto out;
		}

		if (!efi_signature_check_signers(msg, dbx)) {
			ret = false;
			log_debug("Signer(s) in \"dbx\"\n");
			goto out;
		}

		/* try white-list */
		if (!efi_signature_verify(regs, msg, db, dbx)) {
			log_debug("Signature was not verified by \"db\"\n");
			continue;
		}

		/*
		 * now calculate an image's hash value and compare it with
		 * a messaged digest embedded in pkcs7's contentInfo
		 */
		if (efi_image_verify_digest(regs, msg)) {
			ret = true;
			continue;
		}

		log_debug("Message digest doesn't match\n");
	}

	/* last resort try the image sha256 hash in db */
	if (!ret && efi_signature_lookup_digest(regs, db, false))
		ret = true;

out:
	efi_sigstore_free(db);
	efi_sigstore_free(dbx);
	pkcs7_free_message(msg);
	free(regs);
	if (new_efi != efi)
		free(new_efi);

	log_debug("%s: Exit, %d\n", __func__, ret);
	return ret;
}
#else
static bool efi_image_authenticate(void *efi, size_t efi_size)
{
	return true;
}
#endif /* CONFIG_EFI_SECURE_BOOT */

/**
 * efi_check_pe() - check if a memory buffer contains a PE-COFF image
 *
 * @buffer:	buffer to check
 * @size:	size of buffer
 * @nt_header:	on return pointer to NT header of PE-COFF image
 * Return:	EFI_SUCCESS if the buffer contains a PE-COFF image
 */
efi_status_t efi_check_pe(void *buffer, size_t size, void **nt_header)
{
	IMAGE_DOS_HEADER *dos = buffer;
	IMAGE_NT_HEADERS64 *nt;

	if (size < sizeof(*dos))
		return EFI_INVALID_PARAMETER;

	/* Check for DOS magix */
	if (dos->e_magic != IMAGE_DOS_SIGNATURE)
		return EFI_INVALID_PARAMETER;

	/*
	 * Check if the image section header fits into the file. Knowing that at
	 * least one section header follows we only need to check for the length
	 * of the 64bit header which is longer than the 32bit header.
	 */
	if (dos->e_lfanew > size ||
	    size - dos->e_lfanew < sizeof(*nt))
		return EFI_INVALID_PARAMETER;
	nt = (IMAGE_NT_HEADERS64 *)((u8 *)buffer + dos->e_lfanew);

	/* Check for PE-COFF magic */
	if (nt->Signature != IMAGE_NT_SIGNATURE)
		return EFI_INVALID_PARAMETER;

	if (nt_header)
		*nt_header = nt;

	return EFI_SUCCESS;
}

/**
 * section_size() - determine size of section
 *
 * The size of a section in memory if normally given by VirtualSize.
 * If VirtualSize is not provided, use SizeOfRawData.
 *
 * @sec:	section header
 * Return:	size of section in memory
 */
static u32 section_size(IMAGE_SECTION_HEADER *sec)
{
	if (sec->Misc.VirtualSize)
		return sec->Misc.VirtualSize;
	else
		return sec->SizeOfRawData;
}

/**
 * efi_load_pe() - relocate EFI binary
 *
 * This function loads all sections from a PE binary into a newly reserved
 * piece of memory. On success the entry point is returned as handle->entry.
 *
 * @handle:		loaded image handle
 * @efi:		pointer to the EFI binary
 * @efi_size:		size of @efi binary
 * @loaded_image_info:	loaded image protocol
 * Return:		status code
 */
efi_status_t efi_load_pe(struct efi_loaded_image_obj *handle,
			 void *efi, size_t efi_size,
			 struct efi_loaded_image *loaded_image_info)
{
	IMAGE_NT_HEADERS32 *nt;
	IMAGE_SECTION_HEADER *sections;
	int num_sections;
	void *efi_reloc;
	int i;
	const IMAGE_BASE_RELOCATION *rel;
	unsigned long rel_size;
	int rel_idx = IMAGE_DIRECTORY_ENTRY_BASERELOC;
	uint64_t image_base;
	unsigned long virt_size = 0;
	size_t hdr_size;
	int supported = 0;
	efi_status_t ret;

	ret = efi_check_pe(efi, efi_size, (void **)&nt);
	if (ret != EFI_SUCCESS) {
		EFI_PRINT("Not a PE-COFF file\n");
		return EFI_LOAD_ERROR;
	}

	for (i = 0; machines[i]; i++)
		if (machines[i] == nt->FileHeader.Machine) {
			supported = 1;
			break;
		}

	if (!supported) {
		EFI_PRINT("Machine type 0x%04x is not supported\n",
			  nt->FileHeader.Machine);
		return EFI_LOAD_ERROR;
	}

	num_sections = nt->FileHeader.NumberOfSections;
	sections = (void *)&nt->OptionalHeader +
			    nt->FileHeader.SizeOfOptionalHeader;

	if (efi_size < ((void *)sections + sizeof(sections[0]) * num_sections
			- efi)) {
		EFI_PRINT("Invalid number of sections: %d\n", num_sections);
		return EFI_LOAD_ERROR;
	}

	/* Authenticate an image */
	if (efi_image_authenticate(efi, efi_size)) {
		handle->auth_status = EFI_IMAGE_AUTH_PASSED;
	} else {
		handle->auth_status = EFI_IMAGE_AUTH_FAILED;
		EFI_PRINT("Image not authenticated\n");
	}

	/*
	 * The PE headers, up to the end of the section table, are copied to
	 * the start of the loaded image. The check above keeps the section
	 * table within the image.
	 */
	hdr_size = (void *)(sections + num_sections) - efi;

	/* Calculate upper virtual address boundary */
	for (i = num_sections - 1; i >= 0; i--) {
		IMAGE_SECTION_HEADER *sec = &sections[i];
		u32 end;

		/*
		 * VirtualAddress and section_size() are both u32, so their sum
		 * wraps around at 4 GiB, on 64bit systems too. A wrapped end
		 * would make virt_size too small for the memset() and memcpy()
		 * below.
		 */
		if (__builtin_add_overflow(sec->VirtualAddress,
					   section_size(sec), &end)) {
			EFI_PRINT("Section %d virtual address overflow\n", i);
			return EFI_LOAD_ERROR;
		}

		/* The raw data of the section must lie within the image */
		if (!pe_range_ok(efi_size, sec->PointerToRawData,
				 sec->SizeOfRawData)) {
			EFI_PRINT("Section %d exceeds image size\n", i);
			return EFI_LOAD_ERROR;
		}

		/*
		 * A section that takes up memory must not overlap the headers,
		 * which are loaded first.
		 */
		if (section_size(sec) && sec->VirtualAddress < hdr_size) {
			EFI_PRINT("Section %d overlaps the PE headers\n", i);
			return EFI_LOAD_ERROR;
		}

		virt_size = max_t(unsigned long, virt_size, end);
	}

	/* The loaded image must hold the headers */
	if (virt_size < hdr_size) {
		EFI_PRINT("No section after the PE headers\n");
		return EFI_LOAD_ERROR;
	}

	/* Read 32/64bit specific header bits */
	if (nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
		IMAGE_NT_HEADERS64 *nt64 = (void *)nt;
		IMAGE_OPTIONAL_HEADER64 *opt = &nt64->OptionalHeader;
		image_base = opt->ImageBase;
		ret = efi_set_code_and_data_type(loaded_image_info,
						 opt->Subsystem);
		if (ret != EFI_SUCCESS)
			goto err;
		handle->image_type = opt->Subsystem;
		efi_reloc = efi_alloc_aligned_pages(virt_size,
						    loaded_image_info->image_code_type,
						    opt->SectionAlignment);
		if (!efi_reloc) {
			EFI_PRINT("Out of memory\n");
			ret = EFI_OUT_OF_RESOURCES;
			goto err;
		}
		handle->entry = efi_reloc + opt->AddressOfEntryPoint;
		rel_size = opt->NumberOfRvaAndSizes > rel_idx ?
			   opt->DataDirectory[rel_idx].Size : 0;
		rel = efi_reloc + opt->DataDirectory[rel_idx].VirtualAddress;
	} else if (nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
		IMAGE_OPTIONAL_HEADER32 *opt = &nt->OptionalHeader;
		image_base = opt->ImageBase;
		ret = efi_set_code_and_data_type(loaded_image_info,
						 opt->Subsystem);
		if (ret != EFI_SUCCESS)
			goto err;
		handle->image_type = opt->Subsystem;
		efi_reloc = efi_alloc_aligned_pages(virt_size,
						    loaded_image_info->image_code_type,
						    opt->SectionAlignment);
		if (!efi_reloc) {
			EFI_PRINT("Out of memory\n");
			ret = EFI_OUT_OF_RESOURCES;
			goto err;
		}
		handle->entry = efi_reloc + opt->AddressOfEntryPoint;
		rel_size = opt->NumberOfRvaAndSizes > rel_idx ?
			   opt->DataDirectory[rel_idx].Size : 0;
		rel = efi_reloc + opt->DataDirectory[rel_idx].VirtualAddress;
	} else {
		EFI_PRINT("Invalid optional header magic %x\n",
			  nt->OptionalHeader.Magic);
		ret = EFI_LOAD_ERROR;
		goto err;
	}

#if IS_ENABLED(CONFIG_EFI_TCG2_PROTOCOL)
	/* Measure an PE/COFF image */
	ret = tcg2_measure_pe_image(efi, efi_size, handle, loaded_image_info);
	if (ret != EFI_SUCCESS && ret != EFI_VOLUME_FULL) {
		/*
		 * The TCG2 protocol is installed but no TPM device is found,
		 * the image cannot be hashed or the PCR cannot be extended.
		 * Do not start an image that has not been measured. A full
		 * event log is no error: the PCR has been extended all the same.
		 */
		EFI_PRINT("PE image measurement failed\n");
		handle->auth_status = EFI_IMAGE_AUTH_FAILED;
	}
#endif

	/* Copy PE headers */
	memcpy(efi_reloc, efi, hdr_size);

	/* Load sections into RAM */
	for (i = num_sections - 1; i >= 0; i--) {
		IMAGE_SECTION_HEADER *sec = &sections[i];
		u32 copy_size = section_size(sec);

		if (copy_size > sec->SizeOfRawData) {
			copy_size = sec->SizeOfRawData;
			memset(efi_reloc + sec->VirtualAddress, 0,
			       sec->Misc.VirtualSize);
		}
		memcpy(efi_reloc + sec->VirtualAddress,
		       efi + sec->PointerToRawData,
		       copy_size);
	}

	/* Run through relocations */
	if (efi_loader_relocate(rel, rel_size, efi_reloc,
				(unsigned long)image_base,
				virt_size) != EFI_SUCCESS) {
		efi_free_pages((uintptr_t)efi_reloc,
			       (virt_size + EFI_PAGE_MASK) >> EFI_PAGE_SHIFT);
		ret = EFI_LOAD_ERROR;
		goto err;
	}

	/* Flush cache */
	flush_cache(map_to_sysmem(efi_reloc),
		    ALIGN(virt_size, EFI_CACHELINE_SIZE));

	/*
	 * If on x86 a write affects a prefetched instruction,
	 * the prefetch queue is invalidated.
	 */
	if (!CONFIG_IS_ENABLED(X86))
		invalidate_icache_all();

	/* Populate the loaded image interface bits */
	loaded_image_info->image_base = efi_reloc;
	loaded_image_info->image_size = virt_size;

	if (handle->auth_status == EFI_IMAGE_AUTH_PASSED)
		return EFI_SUCCESS;
	else
		return EFI_SECURITY_VIOLATION;

err:
	return ret;
}
