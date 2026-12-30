// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2022 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <dm.h>
#include <expo.h>
#include <menu.h>
#include <video.h>
#include <linux/input.h>
#include <test/ut.h>
#include <test/video.h>
#include "bootstd_common.h"
#include <test/cedit-test.h>
#include "../../boot/scene_internal.h"

enum {
	/* scenes */
	SCENE1		= 7,
	SCENE2,

	/* objects */
	OBJ_LOGO,
	OBJ_TEXT,
	OBJ_TEXT2,
	OBJ_TEXT3,
	OBJ_MENU,
	OBJ_MENU_TITLE,
	OBJ_BOX,
	OBJ_BOX2,
	OBJ_TEXTED,

	/* strings */
	STR_SCENE_TITLE,

	STR_TEXT,
	STR_TEXT2,
	STR_TEXT3,
	STR_TEXTED,
	STR_MENU_TITLE,
	STR_POINTER_TEXT,

	STR_ITEM1_LABEL,
	STR_ITEM1_DESC,
	STR_ITEM1_KEY,
	STR_ITEM1_PREVIEW,

	STR_ITEM2_LABEL,
	STR_ITEM2_DESC,
	STR_ITEM2_KEY,
	STR_ITEM2_PREVIEW,

	STR_ITEM3_LABEL,

	STR_ITEM4_LABEL,

	/* menu items */
	ITEM1,
	ITEM1_LABEL,
	ITEM1_DESC,
	ITEM1_KEY,
	ITEM1_PREVIEW,

	ITEM2,
	ITEM2_LABEL,
	ITEM2_DESC,
	ITEM2_KEY,
	ITEM2_PREVIEW,

	ITEM3,
	ITEM3_LABEL,

	ITEM4,
	ITEM4_LABEL,

	/* pointer to current item */
	POINTER_TEXT,
};

#define BAD_POINTER	((void *)1)

/* names for various things */
#define EXPO_NAME	"my menus"
#define SCENE_NAME1	"main"
#define SCENE_NAME2	"second"
#define SCENE_TITLE	"Main Menu"
#define LOGO_NAME	"logo"

/* Check base expo support */
static int expo_base(struct unit_test_state *uts)
{
	struct udevice *dev;
	struct expo *exp;
	ulong start_mem;
	char name[100];
	int i;

	ut_assertok(uclass_first_device_err(UCLASS_VIDEO, &dev));

	start_mem = ut_check_free();

	exp = NULL;
	strcpy(name, EXPO_NAME);
	ut_assertok(expo_new(name, NULL, &exp));
	*name = '\0';
	ut_assertnonnull(exp);
	ut_asserteq(0, exp->scene_id);
	ut_asserteq(EXPOID_BASE_ID, exp->next_id);

	/* Make sure the name was allocated */
	ut_assertnonnull(exp->name);
	ut_asserteq_str(EXPO_NAME, exp->name);

	ut_assertok(expo_set_display(exp, dev));
	expo_destroy(exp);
	ut_assertok(ut_check_delta(start_mem));

	/* test handling out-of-memory conditions */
	for (i = 0; i < 2; i++) {
		struct expo *exp2;

		malloc_enable_testing(i);
		exp2 = BAD_POINTER;
		ut_asserteq(-ENOMEM, expo_new(EXPO_NAME, NULL, &exp2));
		ut_asserteq_ptr(BAD_POINTER, exp2);
		malloc_disable_testing();
	}

	return 0;
}
BOOTSTD_TEST(expo_base, UTF_DM | UTF_SCAN_FDT);

/* Check creating a scene */
static int expo_scene(struct unit_test_state *uts)
{
	struct scene *scn;
	struct expo *exp;
	ulong start_mem;
	char name[100];
	int id, title_id;

	start_mem = ut_check_free();

	ut_assertok(expo_new(EXPO_NAME, NULL, &exp));

	scn = NULL;
	ut_asserteq(EXPOID_BASE_ID, exp->next_id);
	strcpy(name, SCENE_NAME1);
	id = scene_new(exp, name, SCENE1, &scn);
	*name = '\0';
	ut_assertnonnull(scn);
	ut_asserteq(SCENE1, id);
	ut_asserteq(SCENE1 + 1, exp->next_id);
	ut_asserteq_ptr(exp, scn->expo);

	/* Make sure the name was allocated */
	ut_assertnonnull(scn->name);
	ut_asserteq_str(SCENE_NAME1, scn->name);

	/* Set the title */
	title_id = expo_str(exp, "title", STR_SCENE_TITLE, SCENE_TITLE);
	ut_assert(title_id >= 0);

	/* Use an allocated ID - this will be allocated after the title str */
	scn = NULL;
	id = scene_new(exp, SCENE_NAME2, 0, &scn);
	ut_assertnonnull(scn);
	scn->title_id = title_id;
	ut_asserteq(STR_SCENE_TITLE + 1, id);
	ut_asserteq(STR_SCENE_TITLE + 2, exp->next_id);
	ut_asserteq_ptr(exp, scn->expo);

	ut_asserteq_str(SCENE_NAME2, scn->name);
	ut_asserteq(title_id, scn->title_id);

	expo_destroy(exp);

	ut_assertok(ut_check_delta(start_mem));

	return 0;
}
BOOTSTD_TEST(expo_scene, UTF_DM | UTF_SCAN_FDT);

/* Check creating a scene with no ID */
static int expo_scene_no_id(struct unit_test_state *uts)
{
	struct scene *scn;
	struct expo *exp;
	char name[100];
	int id;

	ut_assertok(expo_new(EXPO_NAME, NULL, &exp));
	ut_asserteq(EXPOID_BASE_ID, exp->next_id);

	strcpy(name, SCENE_NAME1);
	id = scene_new(exp, SCENE_NAME1, 0, &scn);
	ut_asserteq(EXPOID_BASE_ID, scn->id);

	return 0;
}
BOOTSTD_TEST(expo_scene_no_id, UTF_DM | UTF_SCAN_FDT);

/* Check creating a scene with objects */
static int expo_object(struct unit_test_state *uts)
{
	struct scene_obj_img *img;
	struct scene_obj_txt *txt;
	struct scene *scn;
	struct expo *exp;
	ulong start_mem;
	char name[100];
	char *data;
	int id;

	start_mem = ut_check_free();

	ut_assertok(expo_new(EXPO_NAME, NULL, &exp));
	id = scene_new(exp, SCENE_NAME1, SCENE1, &scn);
	ut_assert(id > 0);

	ut_asserteq(0, scene_obj_count(scn));

	data = NULL;
	strcpy(name, LOGO_NAME);
	id = scene_img(scn, name, OBJ_LOGO, data, &img);
	ut_assert(id > 0);
	*name = '\0';
	ut_assertnonnull(img);
	ut_asserteq(OBJ_LOGO, id);
	ut_asserteq(OBJ_LOGO + 1, exp->next_id);
	ut_asserteq_ptr(scn, img->obj.scene);
	ut_asserteq(SCENEOBJT_IMAGE, img->obj.type);

	ut_asserteq_ptr(data, img->data);

	/* Make sure the name was allocated */
	ut_assertnonnull(scn->name);
	ut_asserteq_str(SCENE_NAME1, scn->name);

	ut_asserteq(1, scene_obj_count(scn));

	id = scene_txt_str(scn, "text", OBJ_TEXT, STR_TEXT, "my string", &txt);
	ut_assert(id > 0);
	ut_assertnonnull(txt);
	ut_asserteq(OBJ_TEXT, id);
	ut_asserteq(SCENEOBJT_TEXT, txt->obj.type);
	ut_asserteq(2, scene_obj_count(scn));

	/* Check passing NULL as the final parameter */
	id = scene_txt_str(scn, "text2", OBJ_TEXT2, STR_TEXT2, "another string",
			   NULL);
	ut_assert(id > 0);
	ut_asserteq(3, scene_obj_count(scn));

	expo_destroy(exp);

	ut_assertok(ut_check_delta(start_mem));

	return 0;
}
BOOTSTD_TEST(expo_object, UTF_DM | UTF_SCAN_FDT);

/* Check setting object attributes and using themes */
static int expo_object_attr(struct unit_test_state *uts)
{
	struct scene_obj_menu *menu;
	struct scene_obj_img *img;
	struct scene_obj_txt *txt;
	struct scene *scn;
	struct expo *exp;
	ulong start_mem;
	char name[100];
	ofnode node;
	char *data;
	int id;

	start_mem = ut_check_free();

	ut_assertok(expo_new(EXPO_NAME, NULL, &exp));
	id = scene_new(exp, SCENE_NAME1, SCENE1, &scn);
	ut_assert(id > 0);

	data = NULL;
	id = scene_img(scn, LOGO_NAME, OBJ_LOGO, data, &img);
	ut_assert(id > 0);

	ut_assertok(scene_obj_set_pos(scn, OBJ_LOGO, 123, 456));
	ut_asserteq(123, img->obj.bbox.x0);
	ut_asserteq(456, img->obj.bbox.y0);

	ut_asserteq(-ENOENT, scene_obj_set_pos(scn, OBJ_TEXT2, 0, 0));

	id = scene_txt_str(scn, "text", OBJ_TEXT, STR_TEXT, "my string", &txt);
	ut_assert(id > 0);

	strcpy(name, "font2");
	ut_assertok(scene_txt_set_font(scn, OBJ_TEXT, name, 42));
	ut_asserteq_ptr(name, txt->gen.font_name);
	ut_asserteq(42, txt->gen.font_size);

	ut_asserteq(-ENOENT, scene_txt_set_font(scn, OBJ_TEXT2, name, 42));

	id = scene_menu(scn, "main", OBJ_MENU, &menu);
	ut_assert(id > 0);

	ut_assertok(scene_menu_set_title(scn, OBJ_MENU, OBJ_TEXT));

	ut_asserteq(-ENOENT, scene_menu_set_title(scn, OBJ_TEXT2, OBJ_TEXT));
	ut_asserteq(-EINVAL, scene_menu_set_title(scn, OBJ_MENU, OBJ_TEXT2));

	node = ofnode_path("/bootstd/theme");
	ut_assert(ofnode_valid(node));
	ut_assertok(expo_apply_theme(exp, node));
	ut_asserteq(30, txt->gen.font_size);

	expo_destroy(exp);

	ut_assertok(ut_check_delta(start_mem));

	return 0;
}
BOOTSTD_TEST(expo_object_attr, UTF_DM | UTF_SCAN_FDT);

/**
 * struct test_iter_priv - private data for expo-iterator test
 *
 * @count: number of scene objects
 * @menu_count: number of menus
 * @fail_at: item ID at which to return an error
 */
struct test_iter_priv {
	int count;
	int menu_count;
	int fail_at;
};

int h_test_iter(struct scene_obj *obj, void *vpriv)
{
	struct test_iter_priv *priv = vpriv;

	if (priv->fail_at == obj->id)
		return -EINVAL;

	priv->count++;
	if (obj->type == SCENEOBJT_MENU)
		priv->menu_count++;

	return 0;
}

/* Check creating a scene with a menu */
static int expo_object_menu(struct unit_test_state *uts)
{
	struct scene_obj_menu *menu;
	struct scene_menitem *item;
	int id, label_id, desc_id, key_id, pointer_id, preview_id;
	struct scene_obj_txt *ptr, *name1, *desc1, *key1, *tit, *prev1;
	struct test_iter_priv priv;
	struct scene *scn;
	struct expo *exp;
	ulong start_mem;

	start_mem = ut_check_free();

	ut_assertok(expo_new(EXPO_NAME, NULL, &exp));
	id = scene_new(exp, SCENE_NAME1, SCENE1, &scn);
	ut_assert(id > 0);

	id = scene_menu(scn, "main", OBJ_MENU, &menu);
	ut_assert(id > 0);
	ut_assertnonnull(menu);
	ut_asserteq(OBJ_MENU, id);
	ut_asserteq(SCENEOBJT_MENU, menu->obj.type);
	ut_asserteq(0, menu->title_id);
	ut_asserteq(0, menu->pointer_id);

	ut_assertok(scene_obj_set_pos(scn, OBJ_MENU, 50, 400));
	ut_asserteq(50, menu->obj.bbox.x0);
	ut_asserteq(400, menu->obj.bbox.y0);

	id = scene_txt_str(scn, "title", OBJ_MENU_TITLE, STR_MENU_TITLE,
			   "Main Menu", &tit);
	ut_assert(id > 0);
	ut_assertok(scene_menu_set_title(scn, OBJ_MENU, OBJ_MENU_TITLE));
	ut_asserteq(OBJ_MENU_TITLE, menu->title_id);

	pointer_id = scene_txt_str(scn, "cur_item", POINTER_TEXT,
				   STR_POINTER_TEXT, ">", &ptr);
	ut_assert(pointer_id > 0);

	ut_assertok(scene_menu_set_pointer(scn, OBJ_MENU, POINTER_TEXT));
	ut_asserteq(POINTER_TEXT, menu->pointer_id);

	label_id = scene_txt_str(scn, "label1", ITEM1_LABEL, STR_ITEM1_LABEL,
				 "Play", &name1);
	ut_assert(label_id > 0);

	desc_id = scene_txt_str(scn, "desc1", ITEM1_DESC, STR_ITEM1_DESC,
				"Lord Melchett", &desc1);
	ut_assert(desc_id > 0);

	key_id = scene_txt_str(scn, "item1-key", ITEM1_KEY, STR_ITEM1_KEY, "1",
			       &key1);
	ut_assert(key_id > 0);

	preview_id = scene_txt_str(scn, "item1-preview", ITEM1_PREVIEW,
				   STR_ITEM1_PREVIEW, "(preview1)", &prev1);
	ut_assert(preview_id > 0);

	id = scene_menuitem(scn, OBJ_MENU, "linux", ITEM1, ITEM1_KEY,
			    ITEM1_LABEL, ITEM1_DESC, ITEM1_PREVIEW, 0, &item);
	ut_asserteq(ITEM1, id);
	ut_asserteq(id, item->id);
	ut_asserteq(key_id, item->key_id);
	ut_asserteq(label_id, item->label_id);
	ut_asserteq(desc_id, item->desc_id);
	ut_asserteq(preview_id, item->preview_id);

	ut_assertok(scene_arrange(scn));

	/* arranging the scene should cause the first item to become current */
	ut_asserteq(id, menu->cur_item_id);

	/* the title should be at the top */
	ut_asserteq(menu->obj.bbox.x0, tit->obj.bbox.x0);
	ut_asserteq(menu->obj.bbox.y0, tit->obj.bbox.y0);

	/* the first item should be next */
	ut_asserteq(menu->obj.bbox.x0, name1->obj.bbox.x0);
	ut_asserteq(menu->obj.bbox.y0 + 32, name1->obj.bbox.y0);

	ut_asserteq(menu->obj.bbox.x0 + 230, key1->obj.bbox.x0);
	ut_asserteq(menu->obj.bbox.y0 + 32, key1->obj.bbox.y0);

	ut_asserteq(menu->obj.bbox.x0 + 200, ptr->obj.bbox.x0);
	ut_asserteq(menu->obj.bbox.y0 + 32, ptr->obj.bbox.y0);

	ut_asserteq(menu->obj.bbox.x0 + 280, desc1->obj.bbox.x0);
	ut_asserteq(menu->obj.bbox.y0 + 32, desc1->obj.bbox.y0);

	ut_asserteq(-4, prev1->obj.bbox.x0);
	ut_asserteq(menu->obj.bbox.y0 + 32, prev1->obj.bbox.y0);
	ut_asserteq(true, prev1->obj.flags & SCENEOF_HIDE);

	/* check iterating through scene items */
	memset(&priv, '\0', sizeof(priv));
	ut_assertok(expo_iter_scene_objs(exp, h_test_iter, &priv));
	ut_asserteq(7, priv.count);
	ut_asserteq(1, priv.menu_count);

	/* check the iterator failing part way through iteration */
	memset(&priv, '\0', sizeof(priv));
	priv.fail_at = key_id;
	ut_asserteq(-EINVAL, expo_iter_scene_objs(exp, h_test_iter, &priv));

	/* 2 items (preview_id and the menuitem) are after key_id, 7 - 2 = 5 */
	ut_asserteq(5, priv.count);

	/* menu is first, so is still processed */
	ut_asserteq(1, priv.menu_count);

	expo_destroy(exp);

	ut_assertok(ut_check_delta(start_mem));

	return 0;
}
BOOTSTD_TEST(expo_object_menu, UTF_DM | UTF_SCAN_FDT);

/* Check rendering a scene */
static int expo_render_image(struct unit_test_state *uts)
{
	struct scene_obj_menu *menu;
	struct scene *scn, *scn2;
	struct abuf orig, *text;
	struct expo_action act;
	struct scene_obj *obj;
	struct udevice *dev;
	struct expo *exp;
	int id;

	ut_assertok(uclass_first_device_err(UCLASS_VIDEO, &dev));

	ut_assertok(expo_new(EXPO_NAME, NULL, &exp));
	id = scene_new(exp, SCENE_NAME1, SCENE1, &scn);
	ut_assert(id > 0);
	ut_assertok(expo_set_display(exp, dev));

	id = scene_img(scn, "logo", OBJ_LOGO, video_get_u_boot_logo(), NULL);
	ut_assert(id > 0);
	ut_assertok(scene_obj_set_pos(scn, OBJ_LOGO, 50, 20));

	id = scene_txt_str(scn, "text", OBJ_TEXT, STR_TEXT, "my string", NULL);
	ut_assert(id > 0);
	ut_assertok(scene_txt_set_font(scn, OBJ_TEXT, "cantoraone_regular",
				       40));
	ut_assertok(scene_obj_set_pos(scn, OBJ_TEXT, 400, 100));

	id = scene_txt_str(scn, "text", OBJ_TEXT2, STR_TEXT2, "another string",
			   NULL);
	ut_assert(id > 0);
	ut_assertok(scene_txt_set_font(scn, OBJ_TEXT2, "nimbus_sans_l_regular",
				       60));
	ut_assertok(scene_obj_set_pos(scn, OBJ_TEXT2, 200, 600));

	/* this string is clipped as it extends beyond its bottom bound */
	id = scene_txt_str(scn, "text", OBJ_TEXT3, STR_TEXT3,
			   "this is yet\nanother string, with word-wrap and it goes on for quite a while",
			   NULL);
	ut_assert(id > 0);
	ut_assertok(scene_txt_set_font(scn, OBJ_TEXT3, "nimbus_sans_l_regular",
				       60));
	ut_assertok(scene_obj_set_bbox(scn, OBJ_TEXT3, 500, 200, 1000, 350));

	id = scene_menu(scn, "main", OBJ_MENU, &menu);
	ut_assert(id > 0);

	id = scene_txt_str(scn, "title", OBJ_MENU_TITLE, STR_MENU_TITLE,
			   "Main Menu", NULL);
	ut_assert(id > 0);
	ut_assertok(scene_menu_set_title(scn, OBJ_MENU, OBJ_MENU_TITLE));

	id = scene_txt_str(scn, "cur_item", POINTER_TEXT, STR_POINTER_TEXT, ">",
			   NULL);
	ut_assert(id > 0);
	ut_assertok(scene_menu_set_pointer(scn, OBJ_MENU, POINTER_TEXT));

	id = scene_txt_str(scn, "label1", ITEM1_LABEL, STR_ITEM1_LABEL, "Play",
			   NULL);
	ut_assert(id > 0);
	id = scene_txt_str(scn, "item1 txt", ITEM1_DESC, STR_ITEM1_DESC,
			   "Lord Melchett", NULL);
	ut_assert(id > 0);
	id = scene_txt_str(scn, "item1-key", ITEM1_KEY, STR_ITEM1_KEY, "1",
			   NULL);
	ut_assert(id > 0);
	id = scene_img(scn, "item1-preview", ITEM1_PREVIEW,
		       video_get_u_boot_logo(), NULL);
	id = scene_menuitem(scn, OBJ_MENU, "item1", ITEM1, ITEM1_KEY,
			    ITEM1_LABEL, ITEM1_DESC, ITEM1_PREVIEW, 0, NULL);
	ut_assert(id > 0);

	id = scene_txt_str(scn, "label2", ITEM2_LABEL, STR_ITEM2_LABEL, "Now",
			   NULL);
	ut_assert(id > 0);
	id = scene_txt_str(scn, "item2 txt", ITEM2_DESC, STR_ITEM2_DESC,
			   "Lord Percy", NULL);
	ut_assert(id > 0);
	id = scene_txt_str(scn, "item2-key", ITEM2_KEY, STR_ITEM2_KEY, "2",
			   NULL);
	ut_assert(id > 0);
	id = scene_img(scn, "item2-preview", ITEM2_PREVIEW,
		       video_get_u_boot_logo(), NULL);
	ut_assert(id > 0);

	id = scene_menuitem(scn, OBJ_MENU, "item2", ITEM2, ITEM2_KEY,
			    ITEM2_LABEL, ITEM2_DESC, ITEM2_PREVIEW, 0, NULL);
	ut_assert(id > 0);

	ut_assertok(scene_obj_set_pos(scn, OBJ_MENU, 50, 400));

	id = scene_box(scn, "box", OBJ_BOX, 3, NULL);
	ut_assert(id > 0);
	ut_assertok(scene_obj_set_bbox(scn, OBJ_BOX, 40, 390, 1000, 510));

	id = scene_box(scn, "box2", OBJ_BOX2, 1, NULL);
	ut_assert(id > 0);
	ut_assertok(scene_obj_set_bbox(scn, OBJ_BOX, 500, 200, 1000, 350));

	id = scene_texted(scn, "editor", OBJ_TEXTED, STR_TEXTED, NULL);
	ut_assert(id > 0);
	ut_assertok(scene_obj_set_bbox(scn, OBJ_TEXTED, 100, 200, 400, 650));
	ut_assertok(expo_edit_str(exp, STR_TEXTED, &orig, &text));

	abuf_printf(text, "This\nis the initial contents of the text editor "
		"but it is quite likely that more will be added later");

	scn2 = expo_lookup_scene_id(exp, SCENE1);
	ut_asserteq_ptr(scn, scn2);
	scn2 = expo_lookup_scene_id(exp, SCENE2);
	ut_assertnull(scn2);

	/* render without a scene */
	ut_asserteq(-ECHILD, expo_render(exp));

	ut_assertok(expo_calc_dims(exp));
	ut_assertok(scene_arrange(scn));

	/* check dimensions of text */
	obj = scene_obj_find(scn, OBJ_TEXT, SCENEOBJT_NONE);
	ut_assertnonnull(obj);
	ut_asserteq(400, obj->bbox.x0);
	ut_asserteq(100, obj->bbox.y0);
	ut_asserteq(400 + 126, obj->bbox.x1);
	ut_asserteq(100 + 40, obj->bbox.y1);

	/* check dimensions of image */
	obj = scene_obj_find(scn, OBJ_LOGO, SCENEOBJT_NONE);
	ut_assertnonnull(obj);
	ut_asserteq(50, obj->bbox.x0);
	ut_asserteq(20, obj->bbox.y0);
	ut_asserteq(50 + 160, obj->bbox.x1);
	ut_asserteq(20 + 160, obj->bbox.y1);

	/* check dimensions of menu labels - both should be the same width */
	obj = scene_obj_find(scn, ITEM1_LABEL, SCENEOBJT_NONE);
	ut_assertnonnull(obj);
	ut_asserteq(50, obj->bbox.x0);
	ut_asserteq(436, obj->bbox.y0);
	ut_asserteq(50 + 29, obj->bbox.x1);
	ut_asserteq(436 + 18, obj->bbox.y1);

	obj = scene_obj_find(scn, ITEM2_LABEL, SCENEOBJT_NONE);
	ut_assertnonnull(obj);
	ut_asserteq(50, obj->bbox.x0);
	ut_asserteq(454, obj->bbox.y0);
	ut_asserteq(50 + 29, obj->bbox.x1);
	ut_asserteq(454 + 18, obj->bbox.y1);

	/* same for the key */
	obj = scene_obj_find(scn, ITEM1_KEY, SCENEOBJT_NONE);
	ut_assertnonnull(obj);
	ut_asserteq(280, obj->bbox.x0);
	ut_asserteq(436, obj->bbox.y0);
	ut_asserteq(280 + 9, obj->bbox.x1);
	ut_asserteq(436 + 18, obj->bbox.y1);

	obj = scene_obj_find(scn, ITEM2_KEY, SCENEOBJT_NONE);
	ut_assertnonnull(obj);
	ut_asserteq(280, obj->bbox.x0);
	ut_asserteq(454, obj->bbox.y0);
	ut_asserteq(280 + 9, obj->bbox.x1);
	ut_asserteq(454 + 18, obj->bbox.y1);

	/* and the description */
	obj = scene_obj_find(scn, ITEM1_DESC, SCENEOBJT_NONE);
	ut_assertnonnull(obj);
	ut_asserteq(330, obj->bbox.x0);
	ut_asserteq(436, obj->bbox.y0);
	ut_asserteq(330 + 89, obj->bbox.x1);
	ut_asserteq(436 + 18, obj->bbox.y1);

	obj = scene_obj_find(scn, ITEM2_DESC, SCENEOBJT_NONE);
	ut_assertnonnull(obj);
	ut_asserteq(330, obj->bbox.x0);
	ut_asserteq(454, obj->bbox.y0);
	ut_asserteq(330 + 89, obj->bbox.x1);
	ut_asserteq(454 + 18, obj->bbox.y1);

	/* check dimensions of menu */
	obj = scene_obj_find(scn, OBJ_MENU, SCENEOBJT_NONE);
	ut_assertnonnull(obj);
	ut_asserteq(50, obj->bbox.x0);
	ut_asserteq(400, obj->bbox.y0);
	ut_asserteq(50 + 160, obj->bbox.x1);
	ut_asserteq(400 + 160, obj->bbox.y1);

	scene_obj_set_width(scn, OBJ_MENU, 170);
	ut_asserteq(50 + 170, obj->bbox.x1);
	scene_obj_set_bbox(scn, OBJ_MENU, 60, 410, 50 + 160, 400 + 160);
	ut_asserteq(60, obj->bbox.x0);
	ut_asserteq(410, obj->bbox.y0);
	ut_asserteq(50 + 160, obj->bbox.x1);
	ut_asserteq(400 + 160, obj->bbox.y1);

	/* reset back to normal */
	scene_obj_set_bbox(scn, OBJ_MENU, 50, 400, 50 + 160, 400 + 160);

	/* render it */
	expo_set_scene_id(exp, SCENE1);
	ut_assertok(expo_render(exp));

	ut_asserteq(0, scn->highlight_id);
	ut_assertok(scene_arrange(scn));
	ut_asserteq(0, scn->highlight_id);

	scene_set_highlight_id(scn, OBJ_MENU);
	ut_assertok(scene_arrange(scn));
	ut_asserteq(OBJ_MENU, scn->highlight_id);
	ut_assertok(expo_render(exp));

	ut_asserteq(19704, video_compress_fb(uts, dev, false));

	/* move down */
	ut_assertok(expo_send_key(exp, BKEY_DOWN));

	ut_assertok(expo_action_get(exp, &act));

	ut_asserteq(EXPOACT_POINT_ITEM, act.type);
	ut_asserteq(ITEM2, act.select.id);
	ut_assertok(scene_menu_select_item(scn, OBJ_MENU, act.select.id));
	ut_asserteq(ITEM2, scene_menu_get_cur_item(scn, OBJ_MENU));
	ut_assertok(scene_arrange(scn));
	ut_assertok(expo_render(exp));
	ut_asserteq(19673, video_compress_fb(uts, dev, false));
	ut_assertok(video_check_copy_fb(uts, dev));

	/* hide the text editor since the following tets don't need it */
	scene_obj_set_hide(scn, OBJ_TEXTED, true);

	/* do some alignment checks */
	ut_assertok(scene_obj_set_halign(scn, OBJ_TEXT3, SCENEOA_CENTRE));
	ut_assertok(expo_render(exp));
	ut_asserteq(16368, video_compress_fb(uts, dev, false));
	ut_assertok(scene_obj_set_halign(scn, OBJ_TEXT3, SCENEOA_RIGHT));
	ut_assertok(expo_render(exp));
	ut_asserteq(16321, video_compress_fb(uts, dev, false));

	ut_assertok(scene_obj_set_halign(scn, OBJ_TEXT3, SCENEOA_LEFT));
	ut_assertok(scene_obj_set_valign(scn, OBJ_TEXT3, SCENEOA_CENTRE));
	ut_assertok(expo_render(exp));
	ut_asserteq(18763, video_compress_fb(uts, dev, false));
	ut_assertok(scene_obj_set_valign(scn, OBJ_TEXT3, SCENEOA_BOTTOM));
	ut_assertok(expo_render(exp));
	ut_asserteq(18714, video_compress_fb(uts, dev, false));

	/* make sure only the preview for the second item is shown */
	obj = scene_obj_find(scn, ITEM1_PREVIEW, SCENEOBJT_NONE);
	ut_asserteq(true, obj->flags & SCENEOF_HIDE);

	obj = scene_obj_find(scn, ITEM2_PREVIEW, SCENEOBJT_NONE);
	ut_asserteq(false, obj->flags & SCENEOF_HIDE);

	/* select it */
	ut_assertok(expo_send_key(exp, BKEY_SELECT));

	ut_assertok(expo_action_get(exp, &act));
	ut_asserteq(EXPOACT_SELECT, act.type);
	ut_asserteq(ITEM2, act.select.id);

	/* make sure the action doesn't come again */
	ut_asserteq(-EAGAIN, expo_action_get(exp, &act));

	/* make sure there was no console output */
	ut_assert_console_end();

	/* now try with the highlight */
	exp->show_highlight = true;
	ut_assertok(scene_arrange(scn));
	ut_assertok(expo_render(exp));
	ut_asserteq(18844, video_compress_fb(uts, dev, false));

	/* now try in text mode */
	expo_set_text_mode(exp, true);
	ut_assertok(expo_render(exp));

	ut_assert_nextline("U-Boot    :    Boot Menu");
	ut_assert_nextline("%s", "");
	ut_assert_nextline("Main Menu");
	ut_assert_nextline("%s", "");
	ut_assert_nextline("       1  Play        Lord Melchett");
	ut_assert_nextline("  >    2  Now         Lord Percy");

	/* Move back up to the first item */
	ut_assertok(expo_send_key(exp, BKEY_UP));

	ut_assertok(expo_action_get(exp, &act));

	ut_asserteq(EXPOACT_POINT_ITEM, act.type);
	ut_asserteq(ITEM1, act.select.id);
	ut_assertok(scene_menu_select_item(scn, OBJ_MENU, act.select.id));

	ut_assertok(expo_render(exp));
	ut_assert_nextline("U-Boot    :    Boot Menu");
	ut_assert_nextline("%s", "");
	ut_assert_nextline("Main Menu");
	ut_assert_nextline("%s", "");
	ut_assert_nextline("  >    1  Play        Lord Melchett");
	ut_assert_nextline("       2  Now         Lord Percy");

	ut_assert_console_end();

	expo_destroy(exp);

	return 0;
}
BOOTSTD_TEST(expo_render_image, UTF_DM | UTF_SCAN_FDT | UTF_CONSOLE);

/* Check building an expo from a devicetree description */
static int expo_test_build(struct unit_test_state *uts)
{
	struct scene_obj_menu *menu;
	struct scene_menitem *item;
	struct scene_obj_txt *txt;
	struct abuf orig, *copy;
	struct scene_obj *obj;
	struct scene *scn;
	struct expo *exp;
	int count;
	ofnode node;

	node = ofnode_path("/cedit");
	ut_assert(ofnode_valid(node));
	ut_assertok(expo_build(node, &exp));

	ut_asserteq_str("name", exp->name);
	ut_asserteq(0, exp->scene_id);
	ut_asserteq(ID_DYNAMIC_START + 24, exp->next_id);
	ut_asserteq(false, exp->popup);

	/* check the scene */
	scn = expo_lookup_scene_id(exp, ID_SCENE1);
	ut_assertnonnull(scn);
	ut_asserteq_str("main", scn->name);
	ut_asserteq(ID_SCENE1, scn->id);
	ut_asserteq(ID_DYNAMIC_START, scn->title_id);
	ut_asserteq(0, scn->highlight_id);

	/* check the title */
	txt = scene_obj_find(scn, scn->title_id, SCENEOBJT_NONE);
	ut_assertnonnull(txt);
	obj = &txt->obj;
	ut_asserteq_ptr(scn, obj->scene);
	ut_asserteq_str("title", obj->name);
	ut_asserteq(scn->title_id, obj->id);
	ut_asserteq(SCENEOBJT_TEXT, obj->type);
	ut_asserteq(0, obj->flags);
	ut_asserteq_str("Test Configuration",
			expo_get_str(exp, txt->gen.str_id));

	/* check the menu */
	menu = scene_obj_find(scn, ID_CPU_SPEED, SCENEOBJT_NONE);
	obj = &menu->obj;
	ut_asserteq_ptr(scn, obj->scene);
	ut_asserteq_str("cpu-speed", obj->name);
	ut_asserteq(ID_CPU_SPEED, obj->id);
	ut_asserteq(SCENEOBJT_MENU, obj->type);
	ut_asserteq(0, obj->flags);

	txt = scene_obj_find(scn, menu->title_id, SCENEOBJT_NONE);
	ut_asserteq_str("CPU speed", expo_get_str(exp, txt->gen.str_id));

	ut_asserteq(0, menu->cur_item_id);
	ut_asserteq(0, menu->pointer_id);

	/* check the items */
	item = list_first_entry(&menu->item_head, struct scene_menitem,
				sibling);
	ut_asserteq_str("00", item->name);
	ut_asserteq(ID_CPU_SPEED_1, item->id);
	ut_asserteq(0, item->key_id);
	ut_asserteq(0, item->desc_id);
	ut_asserteq(0, item->preview_id);
	ut_asserteq(0, item->flags);
	ut_asserteq(0, item->value);

	txt = scene_obj_find(scn, item->label_id, SCENEOBJT_NONE);
	ut_asserteq_str("2 GHz", expo_get_str(exp, txt->gen.str_id));

	count = list_count_nodes(&menu->item_head);
	ut_asserteq(3, count);

	/* try editing some text */
	ut_assertok(expo_edit_str(exp, txt->gen.str_id, &orig, &copy));
	ut_asserteq_str("2 GHz", orig.data);
	ut_asserteq_str("2 GHz", copy->data);

	/* change it and check that things look right */
	abuf_printf(copy, "atlantic %d", 123);
	ut_asserteq_str("2 GHz", orig.data);
	ut_asserteq_str("atlantic 123", copy->data);

	expo_destroy(exp);

	return 0;
}
BOOTSTD_TEST(expo_test_build, UTF_DM);

/* Test section headers in a menu */
static int expo_menu_header(struct unit_test_state *uts)
{
	struct scene_obj_menu *menu;
	struct expo_action act;
	struct scene *scn;
	struct expo *exp;
	ulong start_mem;

	start_mem = ut_check_free();

	ut_assertok(expo_new(EXPO_NAME, NULL, &exp));
	ut_assert(scene_new(exp, SCENE_NAME1, SCENE1, &scn) > 0);
	ut_assert(scene_menu(scn, "main", OBJ_MENU, &menu) > 0);

	/* header, item, header, item */
	ut_assert(scene_txt_str(scn, "h1", ITEM1_LABEL, STR_ITEM1_LABEL, "A",
				NULL) > 0);
	ut_assert(scene_menuitem(scn, OBJ_MENU, "hdr1", ITEM1, 0, ITEM1_LABEL,
				 0, 0, SCENEMIF_HEADER, NULL) > 0);
	ut_assert(scene_txt_str(scn, "l2", ITEM2_LABEL, STR_ITEM2_LABEL, "B",
				NULL) > 0);
	ut_assert(scene_menuitem(scn, OBJ_MENU, "item2", ITEM2, 0, ITEM2_LABEL,
				 0, 0, 0, NULL) > 0);
	ut_assert(scene_txt_str(scn, "h3", ITEM3_LABEL, STR_ITEM3_LABEL, "C",
				NULL) > 0);
	ut_assert(scene_menuitem(scn, OBJ_MENU, "hdr3", ITEM3, 0, ITEM3_LABEL,
				 0, 0, SCENEMIF_HEADER, NULL) > 0);
	ut_assert(scene_txt_str(scn, "l4", ITEM4_LABEL, STR_ITEM4_LABEL, "D",
				NULL) > 0);
	ut_assert(scene_menuitem(scn, OBJ_MENU, "item4", ITEM4, 0, ITEM4_LABEL,
				 0, 0, 0, NULL) > 0);

	/* a header cannot have a key, as it would never fire */
	ut_assert(scene_txt_str(scn, "key", ITEM1_KEY, STR_ITEM1_KEY, "1",
				NULL) > 0);
	ut_asserteq(-EINVAL,
		    scene_menuitem(scn, OBJ_MENU, "bad", ITEM1_DESC, ITEM1_KEY,
				   ITEM1_LABEL, 0, 0, SCENEMIF_HEADER, NULL));

	/* the first selectable item is current, not the header before it */
	ut_assertok(scene_arrange(scn));
	ut_asserteq(ITEM2, menu->cur_item_id);

	/* a header cannot be selected directly */
	ut_asserteq(-EINVAL, scene_menu_select_item(scn, OBJ_MENU, ITEM1));
	ut_asserteq(ITEM2, menu->cur_item_id);

	/* down skips the second header */
	ut_assertok(expo_set_scene_id(exp, SCENE1));
	ut_assertok(expo_send_key(exp, BKEY_DOWN));
	ut_assertok(expo_action_get(exp, &act));
	ut_asserteq(EXPOACT_POINT_ITEM, act.type);
	ut_asserteq(ITEM4, act.select.id);
	ut_assertok(scene_menu_select_item(scn, OBJ_MENU, ITEM4));

	/* nothing selectable below: no action */
	ut_assertok(expo_send_key(exp, BKEY_DOWN));
	ut_asserteq(-EAGAIN, expo_action_get(exp, &act));

	/* up skips the header again */
	ut_assertok(expo_send_key(exp, BKEY_UP));
	ut_assertok(expo_action_get(exp, &act));
	ut_asserteq(ITEM2, act.select.id);
	ut_assertok(scene_menu_select_item(scn, OBJ_MENU, ITEM2));

	/* nothing selectable above: the leading header gives no action */
	ut_assertok(expo_send_key(exp, BKEY_UP));
	ut_asserteq(-EAGAIN, expo_action_get(exp, &act));

	/* selecting a selectable item works... */
	ut_assertok(expo_send_key(exp, BKEY_SELECT));
	ut_assertok(expo_action_get(exp, &act));
	ut_asserteq(EXPOACT_SELECT, act.type);
	ut_asserteq(ITEM2, act.select.id);

	/* ...but selecting while a header is current does nothing */
	menu->cur_item_id = ITEM1;
	ut_assertok(expo_send_key(exp, BKEY_SELECT));
	ut_asserteq(-EAGAIN, expo_action_get(exp, &act));

	expo_destroy(exp);
	ut_assertok(ut_check_delta(start_mem));

	return 0;
}
BOOTSTD_TEST(expo_menu_header, UTF_DM | UTF_SCAN_FDT);

/* Test wrapping around the ends of a menu with up/down keys */
static int expo_menu_wrap(struct unit_test_state *uts)
{
	struct scene_obj_menu *menu;
	struct expo_action act;
	struct scene *scn;
	struct expo *exp;
	ulong start_mem;

	start_mem = ut_check_free();

	ut_assertok(expo_new(EXPO_NAME, NULL, &exp));
	ut_assert(scene_new(exp, SCENE_NAME1, SCENE1, &scn) > 0);
	ut_assert(scene_menu(scn, "main", OBJ_MENU, &menu) > 0);

	/* header, item, header, item */
	ut_assert(scene_txt_str(scn, "h1", ITEM1_LABEL, STR_ITEM1_LABEL, "A",
				NULL) > 0);
	ut_assert(scene_menuitem(scn, OBJ_MENU, "hdr1", ITEM1, 0, ITEM1_LABEL,
				 0, 0, SCENEMIF_HEADER, NULL) > 0);
	ut_assert(scene_txt_str(scn, "l2", ITEM2_LABEL, STR_ITEM2_LABEL, "B",
				NULL) > 0);
	ut_assert(scene_menuitem(scn, OBJ_MENU, "item2", ITEM2, 0, ITEM2_LABEL,
				 0, 0, 0, NULL) > 0);
	ut_assert(scene_txt_str(scn, "h3", ITEM3_LABEL, STR_ITEM3_LABEL, "C",
				NULL) > 0);
	ut_assert(scene_menuitem(scn, OBJ_MENU, "hdr3", ITEM3, 0, ITEM3_LABEL,
				 0, 0, SCENEMIF_HEADER, NULL) > 0);
	ut_assert(scene_txt_str(scn, "l4", ITEM4_LABEL, STR_ITEM4_LABEL, "D",
				NULL) > 0);
	ut_assert(scene_menuitem(scn, OBJ_MENU, "item4", ITEM4, 0, ITEM4_LABEL,
				 0, 0, 0, NULL) > 0);

	ut_assertok(scene_arrange(scn));
	ut_assertok(expo_set_scene_id(exp, SCENE1));

	/* only menus can wrap */
	ut_asserteq(-ENOENT, scene_menu_set_wrap(scn, ITEM2, true));

	/* by default the highlight stops at the first item */
	ut_assertok(expo_send_key(exp, BKEY_UP));
	ut_asserteq(-EAGAIN, expo_action_get(exp, &act));

	/* with wrapping, up goes to the last item, skipping the headers */
	ut_assertok(scene_menu_set_wrap(scn, OBJ_MENU, true));
	ut_assertok(expo_send_key(exp, BKEY_UP));
	ut_assertok(expo_action_get(exp, &act));
	ut_asserteq(EXPOACT_POINT_ITEM, act.type);
	ut_asserteq(ITEM4, act.select.id);
	ut_assertok(scene_menu_select_item(scn, OBJ_MENU, ITEM4));

	/* and down from the last goes back to the first */
	ut_assertok(expo_send_key(exp, BKEY_DOWN));
	ut_assertok(expo_action_get(exp, &act));
	ut_asserteq(ITEM2, act.select.id);

	/* make the last item a header: now only one item is selectable */
	ut_assertok(scene_menu_select_item(scn, OBJ_MENU, ITEM2));
	scene_menuitem_find(menu, ITEM4)->flags |= SCENEMIF_HEADER;
	ut_assertok(expo_send_key(exp, BKEY_DOWN));
	ut_asserteq(-EAGAIN, expo_action_get(exp, &act));
	ut_assertok(expo_send_key(exp, BKEY_UP));
	ut_asserteq(-EAGAIN, expo_action_get(exp, &act));

	expo_destroy(exp);
	ut_assertok(ut_check_delta(start_mem));

	return 0;
}
BOOTSTD_TEST(expo_menu_wrap, UTF_DM | UTF_SCAN_FDT);

/* Test giving a text object its own colour */
static int expo_txt_colour(struct unit_test_state *uts)
{
	struct video_priv *vid_priv;
	struct scene_obj_txt *txt;
	struct scene *scn;
	struct udevice *dev;
	struct expo *exp;
	u32 old_fg;
	int default_size, size;

	ut_assertok(uclass_first_device_err(UCLASS_VIDEO, &dev));
	vid_priv = dev_get_uclass_priv(dev);
	old_fg = vid_priv->colour_fg;

	ut_assertok(expo_new(EXPO_NAME, NULL, &exp));
	ut_assert(scene_new(exp, SCENE_NAME1, SCENE1, &scn) > 0);
	ut_assertok(expo_set_display(exp, dev));

	ut_assert(scene_txt_str(scn, "text", OBJ_TEXT, STR_TEXT, "my string",
				&txt) > 0);
	ut_assertok(scene_obj_set_pos(scn, OBJ_TEXT, 50, 50));
	ut_assertok(expo_set_scene_id(exp, SCENE1));

	/* render with the default colour */
	ut_asserteq(SCENECOL_NONE, txt->gen.colour_type);
	ut_assertok(expo_render(exp));
	default_size = video_compress_fb(uts, dev, false);
	ut_asserteq(652, default_size);

	/*
	 * The TrueType console used by sandbox only does black and white
	 * so check that the text no longer renders as it did before.
	 */
	ut_assertok(scene_txt_set_colour(scn, OBJ_TEXT, VID_LIGHT_BLUE));
	ut_asserteq(SCENECOL_INDEX, txt->gen.colour_type);
	ut_asserteq(VID_LIGHT_BLUE, txt->gen.colour);
	ut_assertok(expo_render(exp));
	size = video_compress_fb(uts, dev, false);
	ut_assert(size != default_size);

	/* black is the default foreground, so the text is as it was */
	ut_assertok(scene_txt_set_colour(scn, OBJ_TEXT, VID_BLACK));
	ut_assertok(expo_render(exp));
	ut_asserteq(default_size, video_compress_fb(uts, dev, false));

	/* the video device's own colour is left as it was */
	ut_asserteq(old_fg, vid_priv->colour_fg);

	/* only text objects have a colour */
	ut_asserteq(-ENOENT, scene_txt_set_colour(scn, 9999, VID_RED));
	ut_asserteq(-ENOENT, scene_txt_set_colour(scn, OBJ_MENU, VID_RED));

	expo_destroy(exp);
	return 0;
}
BOOTSTD_TEST(expo_txt_colour, UTF_DM | UTF_SCAN_FDT | UTF_CONSOLE);

/* Test giving a text object an RGB colour */
static int expo_txt_rgb(struct unit_test_state *uts)
{
	struct video_priv *vid_priv;
	struct scene_obj_txt *txt;
	struct scene *scn;
	struct udevice *dev;
	struct expo *exp;
	int default_size;
	u32 old_fg;

	ut_assertok(uclass_first_device_err(UCLASS_VIDEO, &dev));
	vid_priv = dev_get_uclass_priv(dev);
	old_fg = vid_priv->colour_fg;

	ut_assertok(expo_new(EXPO_NAME, NULL, &exp));
	ut_assert(scene_new(exp, SCENE_NAME1, SCENE1, &scn) > 0);
	ut_assertok(expo_set_display(exp, dev));

	ut_assert(scene_txt_str(scn, "text", OBJ_TEXT, STR_TEXT, "my string",
				&txt) > 0);
	ut_assertok(scene_obj_set_pos(scn, OBJ_TEXT, 50, 50));
	ut_assertok(expo_set_scene_id(exp, SCENE1));

	ut_assertok(expo_render(exp));
	default_size = video_compress_fb(uts, dev, false);

	/*
	 * The TrueType console used by sandbox only does black and white
	 * so check that the text no longer renders as it did before.
	 */
	ut_assertok(scene_txt_set_rgb(scn, OBJ_TEXT, 0xc9d1d9));
	ut_asserteq(SCENECOL_RGB, txt->gen.colour_type);
	ut_asserteq(0xc9d1d9, txt->gen.colour);
	ut_assertok(expo_render(exp));
	ut_assert(default_size != video_compress_fb(uts, dev, false));

	/* the video device's own colour is left as it was */
	ut_asserteq(old_fg, vid_priv->colour_fg);

	/* setting a console colour replaces it and vice versa */
	ut_assertok(scene_txt_set_colour(scn, OBJ_TEXT, VID_BLACK));
	ut_asserteq(SCENECOL_INDEX, txt->gen.colour_type);
	ut_assertok(expo_render(exp));
	ut_asserteq(default_size, video_compress_fb(uts, dev, false));
	ut_assertok(scene_txt_set_rgb(scn, OBJ_TEXT, 0x000000));
	ut_asserteq(SCENECOL_RGB, txt->gen.colour_type);
	ut_assertok(expo_render(exp));
	ut_asserteq(default_size, video_compress_fb(uts, dev, false));

	/* only text objects have a colour */
	ut_assert(scene_menu(scn, "main", OBJ_MENU, NULL) > 0);
	ut_asserteq(-ENOENT, scene_txt_set_rgb(scn, 9999, 0));
	ut_asserteq(-ENOENT, scene_txt_set_rgb(scn, OBJ_MENU, 0));

	expo_destroy(exp);

	return 0;
}
BOOTSTD_TEST(expo_txt_rgb, UTF_DM | UTF_SCAN_FDT | UTF_CONSOLE);

/* Get the value of a pixel in the frame buffer */
static u32 get_pixel(struct video_priv *vid_priv, int x, int y)
{
	void *line = vid_priv->fb + y * vid_priv->line_length;

	switch (VNBYTES(vid_priv->bpix)) {
	case 1:
		return ((u8 *)line)[x];
	case 2:
		return ((u16 *)line)[x];
	default:
		return ((u32 *)line)[x];
	}
}

/* Test drawing a box in its own colour, as used for a horizontal rule */
static int expo_box_rgb(struct unit_test_state *uts)
{
	struct scene_obj_box *box;
	struct video_priv *vid_priv;
	struct scene *scn;
	struct udevice *dev;
	struct expo *exp;
	u32 colour;

	ut_assertok(uclass_first_device_err(UCLASS_VIDEO, &dev));
	vid_priv = dev_get_uclass_priv(dev);

	ut_assertok(expo_new(EXPO_NAME, NULL, &exp));
	ut_assert(scene_new(exp, SCENE_NAME1, SCENE1, &scn) > 0);
	ut_assertok(expo_set_display(exp, dev));

	ut_assert(scene_box(scn, "rule", OBJ_BOX, 2, &box) > 0);
	ut_assertok(scene_obj_set_bbox(scn, OBJ_BOX, 10, 20, 200, 22));
	ut_assertok(expo_set_scene_id(exp, SCENE1));

	/* the box is drawn in the default foreground colour */
	ut_assert(!box->has_rgb);
	ut_assertok(expo_render(exp));
	ut_asserteq(vid_priv->colour_fg, get_pixel(vid_priv, 100, 20));

	/* a different colour is used instead */
	ut_assertok(scene_box_set_rgb(scn, OBJ_BOX, 0x30363d));
	ut_assert(box->has_rgb);
	ut_asserteq(0x30363d, box->rgb);
	ut_assertok(expo_render(exp));
	colour = video_rgb_to_colour(vid_priv, 0x30363d);
	ut_asserteq(colour, get_pixel(vid_priv, 100, 20));
	ut_asserteq(colour, get_pixel(vid_priv, 100, 21));

	/* the box does not extend beyond its bounding box */
	ut_assert(colour != get_pixel(vid_priv, 100, 22));
	ut_assert(colour != get_pixel(vid_priv, 100, 19));

	/* only boxes have a colour */
	ut_assert(scene_txt_str(scn, "text", OBJ_TEXT, STR_TEXT, "my string",
				NULL) > 0);
	ut_asserteq(-ENOENT, scene_box_set_rgb(scn, OBJ_TEXT, 0));
	ut_asserteq(-ENOENT, scene_box_set_rgb(scn, 9999, 0));

	expo_destroy(exp);

	return 0;
}
BOOTSTD_TEST(expo_box_rgb, UTF_DM | UTF_SCAN_FDT | UTF_CONSOLE);

/* Test setting the colours of the highlight bar */
static int expo_highlight_rgb(struct unit_test_state *uts)
{
	struct scene_obj_menu *menu;
	struct video_priv *vid_priv;
	struct scene_obj *obj;
	struct scene *scn;
	struct udevice *dev;
	struct expo *exp;
	u32 old_fg, old_bg, bar;
	int x, y;

	ut_assertok(uclass_first_device_err(UCLASS_VIDEO, &dev));
	vid_priv = dev_get_uclass_priv(dev);
	old_fg = vid_priv->colour_fg;
	old_bg = vid_priv->colour_bg;

	ut_assertok(expo_new(EXPO_NAME, NULL, &exp));
	ut_assert(scene_new(exp, SCENE_NAME1, SCENE1, &scn) > 0);
	ut_assertok(expo_set_display(exp, dev));
	exp->show_highlight = true;

	ut_assert(scene_menu(scn, "main", OBJ_MENU, &menu) > 0);
	ut_assert(scene_txt_str(scn, "label1", ITEM1_LABEL, STR_ITEM1_LABEL,
				"Play", NULL) > 0);
	ut_assert(scene_menuitem(scn, OBJ_MENU, "item1", ITEM1, 0,
				 ITEM1_LABEL, 0, 0, 0, NULL) > 0);
	ut_assertok(scene_obj_set_bbox(scn, OBJ_MENU, 50, 100, 250, 200));
	scene_set_highlight_id(scn, OBJ_MENU);
	ut_assertok(scene_menu_select_item(scn, OBJ_MENU, ITEM1));
	ut_assertok(scene_arrange(scn));
	ut_assertok(expo_set_scene_id(exp, SCENE1));

	/* give the label a size, so the bar has some and pick a point on it */
	ut_assertok(scene_obj_set_bbox(scn, ITEM1_LABEL, 60, 110, 240, 130));
	obj = scene_obj_find(scn, ITEM1_LABEL, SCENEOBJT_NONE);
	ut_assertnonnull(obj);
	ut_asserteq(SCENEOF_POINT, obj->flags & SCENEOF_POINT);
	x = 230;
	y = 112;

	/* by default the bar is the reverse of the normal colours */
	ut_assert(!exp->has_hl_rgb);
	ut_assertok(expo_render(exp));
	bar = get_pixel(vid_priv, x, y);

	expo_set_highlight_rgb(exp, 0x1f6feb, 0xffffff);
	ut_assert(exp->has_hl_rgb);
	ut_asserteq(0x1f6feb, exp->hl_bg_rgb);
	ut_asserteq(0xffffff, exp->hl_fg_rgb);

	/* the bar now uses the chosen colour */
	ut_assertok(expo_render(exp));
	ut_asserteq(video_rgb_to_colour(vid_priv, 0x1f6feb),
		    get_pixel(vid_priv, x, y));
	ut_assert(bar != get_pixel(vid_priv, x, y));

	/* the video device's own colours are left as they were */
	ut_asserteq(old_fg, vid_priv->colour_fg);
	ut_asserteq(old_bg, vid_priv->colour_bg);

	expo_destroy(exp);

	return 0;
}
BOOTSTD_TEST(expo_highlight_rgb, UTF_DM | UTF_SCAN_FDT | UTF_CONSOLE);

/* Test setting the background colour */
static int expo_bg_rgb(struct unit_test_state *uts)
{
	struct video_priv *vid_priv;
	struct scene *scn;
	struct udevice *dev;
	struct expo *exp;
	ulong start_mem;
	u32 old_bg, def_bg;

	ut_assertok(uclass_first_device_err(UCLASS_VIDEO, &dev));
	vid_priv = dev_get_uclass_priv(dev);
	old_bg = vid_priv->colour_bg;
	start_mem = ut_check_free();

	ut_assertok(expo_new(EXPO_NAME, NULL, &exp));
	ut_assert(scene_new(exp, SCENE_NAME1, SCENE1, &scn) > 0);
	ut_assertok(expo_set_display(exp, dev));
	ut_assertok(expo_set_scene_id(exp, SCENE1));

	/* a text object is drawn on the background as well */
	ut_assert(scene_txt_str(scn, "text", OBJ_TEXT, STR_TEXT, "my string",
				NULL) > 0);
	ut_assertok(scene_obj_set_pos(scn, OBJ_TEXT, 50, 50));

	/* by default the display is cleared to black or white */
	ut_assert(!exp->has_bg_rgb);
	ut_assertok(expo_render(exp));
	def_bg = get_pixel(vid_priv, 0, 0);
	ut_asserteq(old_bg, def_bg);
	ut_asserteq(old_bg, vid_priv->colour_bg);

	/* with a colour set the whole display is cleared to it */
	expo_set_bg_rgb(exp, 0x0d1117);
	ut_assert(exp->has_bg_rgb);
	ut_asserteq(0x0d1117, exp->bg_rgb);
	ut_assertok(expo_render(exp));
	ut_assert(def_bg != get_pixel(vid_priv, 0, 0));
	ut_asserteq(video_rgb_to_colour(vid_priv, 0x0d1117),
		    get_pixel(vid_priv, 0, 0));
	ut_asserteq(get_pixel(vid_priv, 0, 0),
		    get_pixel(vid_priv, vid_priv->xsize - 1,
			      vid_priv->ysize - 1));

	/* rendering leaves the video device's own colour as it was */
	ut_asserteq(old_bg, vid_priv->colour_bg);

	expo_destroy(exp);
	ut_assertok(ut_check_delta(start_mem));

	return 0;
}
BOOTSTD_TEST(expo_bg_rgb, UTF_DM | UTF_SCAN_FDT | UTF_CONSOLE);

/* Test that the layout uses the size of the display as the console sees it */
static int expo_rotated_layout(struct unit_test_state *uts)
{
	struct scene_obj_box *box;
	struct video_priv *vid_priv;
	struct scene *scn;
	struct udevice *dev;
	struct expo *exp;
	int rot;

	ut_assertok(uclass_first_device_err(UCLASS_VIDEO, &dev));
	vid_priv = dev_get_uclass_priv(dev);

	ut_assertok(expo_new(EXPO_NAME, NULL, &exp));
	ut_assert(scene_new(exp, SCENE_NAME1, SCENE1, &scn) > 0);
	ut_assertok(expo_set_display(exp, dev));
	ut_assert(scene_box(scn, "frame", OBJ_BOX, 1, NULL) > 0);
	box = scene_obj_find(scn, OBJ_BOX, SCENEOBJT_BOX);
	ut_assertnonnull(box);

	for (rot = 0; rot < 4; rot++) {
		const bool turned = rot % 2;

		vid_priv->rot = rot;
		ut_assertok(scene_obj_set_bbox(scn, OBJ_BOX, 0, 0,
					       SCENEOB_DISPLAY_MAX,
					       SCENEOB_DISPLAY_MAX));
		ut_assertok(scene_arrange(scn));

		/* a quarter turn swaps the width and height seen by expo */
		ut_asserteq(turned ? vid_priv->ysize : vid_priv->xsize,
			    box->obj.bbox.x1);
		ut_asserteq(turned ? vid_priv->xsize : vid_priv->ysize,
			    box->obj.bbox.y1);
	}

	vid_priv->rot = 0;
	expo_destroy(exp);

	return 0;
}
BOOTSTD_TEST(expo_rotated_layout, UTF_DM | UTF_SCAN_FDT | UTF_CONSOLE);
