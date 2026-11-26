/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef __DM_LWIP_TEST_H
#define __DM_LWIP_TEST_H

#include <env.h>
#include <malloc.h>

#include <test/ut.h>

/* Preserve the caller's network settings even when a test assertion fails. */
static inline int lwip_test_with_env(struct unit_test_state *uts,
				     const char *const *names, size_t count,
				     int (*run)(struct unit_test_state *))
{
	char **saved;
	size_t i;
	int ret = -ENOMEM;

	saved = calloc(count, sizeof(*saved));
	ut_assertnonnull(saved);
	for (i = 0; i < count; i++) {
		const char *value = env_get(names[i]);

		if (value) {
			saved[i] = strdup(value);
			if (!saved[i])
				goto out;
		}
	}
	ret = run(uts);
	for (i = 0; i < count; i++)
		if (env_set(names[i], saved[i]))
			ret = -EINVAL;
out:
	while (i)
		free(saved[--i]);
	free(saved);
	ut_assertok(ret);
	return 0;
}

#endif
