/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Data Access Monitor Unit Tests
 */

#ifdef CONFIG_DAMON_KUNIT_TEST

#ifndef _DAMON_CORE_TEST_H
#define _DAMON_CORE_TEST_H

#include <kunit/test.h>
#include <linux/sizes.h>

static void damon_test_regions(struct kunit *test)
{
	struct damon_region *r;
	struct damon_target *t;

	r = damon_new_region(1, 2);
	if (!r)
		kunit_skip(test, "region alloc fail");
	KUNIT_EXPECT_EQ(test, 1ul, r->ar.start);
	KUNIT_EXPECT_EQ(test, 2ul, r->ar.end);
	KUNIT_EXPECT_EQ(test, 0u, r->nr_accesses);

	t = damon_new_target();
	if (!t) {
		damon_free_region(r);
		kunit_skip(test, "target alloc fail");
	}
	KUNIT_EXPECT_EQ(test, 0u, damon_nr_regions(t));

	damon_add_region(r, t);
	KUNIT_EXPECT_EQ(test, 1u, damon_nr_regions(t));

	damon_destroy_region(r, t);
	KUNIT_EXPECT_EQ(test, 0u, damon_nr_regions(t));

	damon_free_target(t);
}

static unsigned int nr_damon_targets(struct damon_ctx *ctx)
{
	struct damon_target *t;
	unsigned int nr_targets = 0;

	damon_for_each_target(t, ctx)
		nr_targets++;

	return nr_targets;
}

static void damon_test_target(struct kunit *test)
{
	struct damon_ctx *c = damon_new_ctx();
	struct damon_target *t;

	if (!c)
		kunit_skip(test, "ctx alloc fail");

	t = damon_new_target();
	if (!t) {
		damon_destroy_ctx(c);
		kunit_skip(test, "target alloc fail");
	}
	KUNIT_EXPECT_EQ(test, 0u, nr_damon_targets(c));

	damon_add_target(c, t);
	KUNIT_EXPECT_EQ(test, 1u, nr_damon_targets(c));

	damon_destroy_target(t, c);
	KUNIT_EXPECT_EQ(test, 0u, nr_damon_targets(c));

	damon_destroy_ctx(c);
}

/*
 * Test kdamond_reset_aggregated()
 *
 * DAMON checks access to each region and aggregates this information as the
 * access frequency of each region.  In detail, it increases '->nr_accesses' of
 * regions that an access has confirmed.  'kdamond_reset_aggregated()' flushes
 * the aggregated information ('->nr_accesses' of each regions) to the result
 * buffer.  As a result of the flushing, the '->nr_accesses' of regions are
 * initialized to zero.
 */
static void damon_test_aggregate(struct kunit *test)
{
	struct damon_ctx *ctx = damon_new_ctx();
	unsigned long saddr[][3] = {{10, 20, 30}, {5, 42, 49}, {13, 33, 55} };
	unsigned long eaddr[][3] = {{15, 27, 40}, {31, 45, 55}, {23, 44, 66} };
	unsigned long accesses[][3] = {{42, 95, 84}, {10, 20, 30}, {0, 1, 2} };
	struct damon_target *t;
	struct damon_region *r;
	int it, ir;

	if (!ctx)
		kunit_skip(test, "ctx alloc fail");

	for (it = 0; it < 3; it++) {
		t = damon_new_target();
		if (!t) {
			damon_destroy_ctx(ctx);
			kunit_skip(test, "target alloc fail");
		}
		damon_add_target(ctx, t);
	}

	it = 0;
	damon_for_each_target(t, ctx) {
		for (ir = 0; ir < 3; ir++) {
			r = damon_new_region(saddr[it][ir], eaddr[it][ir]);
			if (!r) {
				damon_destroy_ctx(ctx);
				kunit_skip(test, "region alloc fail");
			}
			r->nr_accesses = accesses[it][ir];
			damon_add_region(r, t);
		}
		it++;
	}
	kdamond_reset_aggregated(ctx);
	it = 0;
	damon_for_each_target(t, ctx) {
		ir = 0;
		/* '->nr_accesses' should be zeroed */
		damon_for_each_region(r, t) {
			KUNIT_EXPECT_EQ(test, 0u, r->nr_accesses);
			ir++;
		}
		/* regions should be preserved */
		KUNIT_EXPECT_EQ(test, 3, ir);
		it++;
	}
	/* targets also should be preserved */
	KUNIT_EXPECT_EQ(test, 3, it);

	damon_destroy_ctx(ctx);
}

static void damon_test_split_at(struct kunit *test)
{
	struct damon_target *t;
	struct damon_region *r, *r_new;

	t = damon_new_target();
	if (!t)
		kunit_skip(test, "target alloc fail");
	r = damon_new_region(0, 100);
	if (!r) {
		damon_free_target(t);
		kunit_skip(test, "region alloc fail");
	}
	r->nr_accesses = 42;
	r->last_nr_accesses = 15;
	r->age = 10;
	damon_add_region(r, t);
	damon_split_region_at(t, r, 25);
	KUNIT_EXPECT_EQ(test, damon_nr_regions(t), 2);
	if (damon_nr_regions(t) != 2)
		goto out;

	KUNIT_EXPECT_EQ(test, r->ar.start, 0ul);
	KUNIT_EXPECT_EQ(test, r->ar.end, 25ul);

	r_new = damon_next_region(r);
	KUNIT_EXPECT_EQ(test, r_new->ar.start, 25ul);
	KUNIT_EXPECT_EQ(test, r_new->ar.end, 100ul);

	KUNIT_EXPECT_EQ(test, r->nr_accesses, r_new->nr_accesses);
	KUNIT_EXPECT_EQ(test, r->last_nr_accesses, r_new->last_nr_accesses);
	KUNIT_EXPECT_EQ(test, r->age, r_new->age);

out:
	damon_free_target(t);
}

static void damon_test_merge_two(struct kunit *test)
{
	struct damon_target *t;
	struct damon_region *r, *r2, *r3;
	int i;

	t = damon_new_target();
	if (!t)
		kunit_skip(test, "target alloc fail");
	r = damon_new_region(0, 100);
	if (!r) {
		damon_free_target(t);
		kunit_skip(test, "region alloc fail");
	}
	r->nr_accesses = 10;
	r->age = 9;
	damon_add_region(r, t);
	r2 = damon_new_region(100, 300);
	if (!r2) {
		damon_free_target(t);
		kunit_skip(test, "second region alloc fail");
	}
	r2->nr_accesses = 20;
	r2->age = 21;
	damon_add_region(r2, t);

	damon_merge_two_regions(t, r, r2);
	KUNIT_EXPECT_EQ(test, r->ar.start, 0ul);
	KUNIT_EXPECT_EQ(test, r->ar.end, 300ul);
	KUNIT_EXPECT_EQ(test, r->nr_accesses, 16u);
	KUNIT_EXPECT_EQ(test, r->age, 17u);

	i = 0;
	damon_for_each_region(r3, t) {
		KUNIT_EXPECT_PTR_EQ(test, r, r3);
		i++;
	}
	KUNIT_EXPECT_EQ(test, i, 1);

	damon_free_target(t);
}

static struct damon_region *__nth_region_of(struct damon_target *t, int idx)
{
	struct damon_region *r;
	unsigned int i = 0;

	damon_for_each_region(r, t) {
		if (i++ == idx)
			return r;
	}

	return NULL;
}

static void damon_test_merge_regions_of(struct kunit *test)
{
	struct damon_ctx *ctx;
	struct damon_target *t;
	struct damon_region *r;
	unsigned long sa[] = {0, 100, 114, 122, 130, 156, 170, 184, 230};
	unsigned long ea[] = {100, 112, 122, 130, 156, 170, 184, 230, 10170};
	unsigned int nrs[] = {0, 0, 10, 10, 20, 30, 1, 2, 5};

	unsigned long saddrs[] = {0, 114, 130, 156, 170, 230};
	unsigned long eaddrs[] = {112, 130, 156, 170, 230, 10170};
	int i;

	ctx = damon_new_ctx();
	if (!ctx)
		kunit_skip(test, "ctx alloc fail");

	t = damon_new_target();
	if (!t) {
		damon_destroy_ctx(ctx);
		kunit_skip(test, "target alloc fail");
	}
	for (i = 0; i < ARRAY_SIZE(sa); i++) {
		r = damon_new_region(sa[i], ea[i]);
		if (!r) {
			damon_free_target(t);
			damon_destroy_ctx(ctx);
			kunit_skip(test, "region alloc fail");
		}
		r->nr_accesses = nrs[i];
		damon_add_region(r, t);
	}

	damon_merge_regions_of(t, 9, 9999, ctx, true);
	/* 0-112, 114-130, 130-156, 156-170, 170-230, 230-10170 */
	KUNIT_EXPECT_EQ(test, damon_nr_regions(t), 6u);
	if (damon_nr_regions(t) != 6)
		goto out;
	for (i = 0; i < 6; i++) {
		r = __nth_region_of(t, i);
		KUNIT_EXPECT_EQ(test, r->ar.start, saddrs[i]);
		KUNIT_EXPECT_EQ(test, r->ar.end, eaddrs[i]);
	}
out:
	damon_free_target(t);
	damon_destroy_ctx(ctx);
}

static void damon_test_split_regions_of(struct kunit *test)
{
	struct damon_ctx *c;
	struct damon_target *t;
	struct damon_region *r;
	unsigned long sa[] = {0, 300, 500};
	unsigned long ea[] = {220, 400, 700};
	int i;

	c = damon_new_ctx();
	if (!c)
		kunit_skip(test, "ctx alloc fail");

	t = damon_new_target();
	if (!t) {
		damon_destroy_ctx(c);
		kunit_skip(test, "target alloc fail");
	}
	r = damon_new_region(0, 22);
	if (!r) {
		damon_free_target(t);
		damon_destroy_ctx(c);
		kunit_skip(test, "region alloc fail");
	}
	damon_add_region(r, t);
	damon_split_regions_of(c, t, 2, 1);
	KUNIT_EXPECT_LE(test, damon_nr_regions(t), 2u);
	damon_free_target(t);

	t = damon_new_target();
	if (!t) {
		damon_destroy_ctx(c);
		kunit_skip(test, "second target alloc fail");
	}
	r = damon_new_region(0, 220);
	if (!r) {
		damon_free_target(t);
		damon_destroy_ctx(c);
		kunit_skip(test, "second region alloc fail");
	}
	damon_add_region(r, t);
	damon_split_regions_of(c, t, 4, 1);
	KUNIT_EXPECT_LE(test, damon_nr_regions(t), 4u);
	damon_free_target(t);

	t = damon_new_target();
	if (!t) {
		damon_destroy_ctx(c);
		kunit_skip(test, "third target alloc fail");
	}
	for (i = 0; i < ARRAY_SIZE(sa); i++) {
		r = damon_new_region(sa[i], ea[i]);
		if (!r) {
			damon_free_target(t);
			damon_destroy_ctx(c);
			kunit_skip(test, "region alloc fail");
		}
		damon_add_region(r, t);
	}
	damon_split_regions_of(c, t, 4, 5);
	KUNIT_EXPECT_LE(test, damon_nr_regions(t), 12u);
	damon_for_each_region(r, t)
		KUNIT_EXPECT_GE(test, damon_sz_region(r) % 5ul, 0ul);
	damon_free_target(t);

	damon_destroy_ctx(c);
}

/*
 * When the total region count is already above max_nr_regions / 2,
 * kdamond_split_regions() must keep refining the resolution by splitting a
 * fraction of the regions (making progress), without exceeding
 * max_nr_regions.
 */
static void damon_test_split_above_half_progresses(struct kunit *test)
{
	struct damon_ctx *c;
	struct damon_target *t;
	struct damon_region *r;
	unsigned long start;
	unsigned int nr_before, nr_after, i;
	const unsigned int nr_init = 760;
	const unsigned long region_sz = 100;

	c = damon_new_ctx();
	if (!c)
		kunit_skip(test, "ctx alloc fail");

	/* Keep the split arithmetic independent of the page size */
	c->min_region_sz = 1;
	c->attrs.min_nr_regions = 10;
	c->attrs.max_nr_regions = 1500;

	t = damon_new_target();
	if (!t) {
		damon_destroy_ctx(c);
		kunit_skip(test, "target alloc fail");
	}

	for (i = 0; i < nr_init; i++) {
		start = i * region_sz;
		r = damon_new_region(start, start + region_sz);
		if (!r) {
			damon_free_target(t);
			damon_destroy_ctx(c);
			kunit_skip(test, "region alloc fail");
		}
		r->nr_accesses = (i & 1) ? 0 : 100;
		r->age = 5;
		damon_add_region(r, t);
	}

	damon_add_target(c, t);

	nr_before = damon_nr_regions(t);
	/* Above max_nr_regions / 2, so the blanket-split path is skipped */
	KUNIT_EXPECT_GT(test, (unsigned long)nr_before,
			c->attrs.max_nr_regions / 2);

	kdamond_split_regions(c);

	nr_after = damon_nr_regions(t);
	/* Still made progress ... */
	KUNIT_EXPECT_GT(test, nr_after, nr_before);
	/* ... but did not overshoot the configured maximum */
	KUNIT_EXPECT_LE(test, (unsigned long)nr_after,
			c->attrs.max_nr_regions);

	damon_destroy_ctx(c);
}

static void damon_test_ops_registration(struct kunit *test)
{
	struct damon_ctx *c = damon_new_ctx();
	struct damon_operations ops = {.id = DAMON_OPS_VADDR}, bak;
	bool need_cleanup = false;

	if (!c)
		kunit_skip(test, "ctx alloc fail");

	/* DAMON_OPS_VADDR is registered only if CONFIG_DAMON_VADDR is set */
	if (!damon_is_registered_ops(DAMON_OPS_VADDR)) {
		bak.id = DAMON_OPS_VADDR;
		KUNIT_EXPECT_EQ(test, damon_register_ops(&bak), 0);
		need_cleanup = true;
	}

	/* DAMON_OPS_VADDR is ensured to be registered */
	KUNIT_EXPECT_EQ(test, damon_select_ops(c, DAMON_OPS_VADDR), 0);

	/* Double-registration is prohibited */
	KUNIT_EXPECT_EQ(test, damon_register_ops(&ops), -EINVAL);

	/* Unknown ops id cannot be registered */
	KUNIT_EXPECT_EQ(test, damon_select_ops(c, NR_DAMON_OPS), -EINVAL);

	/* Registration should success after unregistration */
	mutex_lock(&damon_ops_lock);
	bak = damon_registered_ops[DAMON_OPS_VADDR];
	damon_registered_ops[DAMON_OPS_VADDR] = (struct damon_operations){};
	mutex_unlock(&damon_ops_lock);

	ops.id = DAMON_OPS_VADDR;
	KUNIT_EXPECT_EQ(test, damon_register_ops(&ops), 0);

	mutex_lock(&damon_ops_lock);
	damon_registered_ops[DAMON_OPS_VADDR] = bak;
	mutex_unlock(&damon_ops_lock);

	/* Check double-registration failure again */
	KUNIT_EXPECT_EQ(test, damon_register_ops(&ops), -EINVAL);

	damon_destroy_ctx(c);

	if (need_cleanup) {
		mutex_lock(&damon_ops_lock);
		damon_registered_ops[DAMON_OPS_VADDR] =
			(struct damon_operations){};
		mutex_unlock(&damon_ops_lock);
	}
}

static void damon_test_set_regions_for(struct kunit *test,
		struct damon_addr_range *old_ranges, int sz_old_ranges,
		struct damon_addr_range *new_ranges, int sz_new_ranges,
		unsigned long min_region_sz,
		struct damon_addr_range *expect_ranges, int sz_expect_ranges)
{
	struct damon_target *t;
	struct damon_region *r;
	int i;

	t = damon_new_target();
	if (!t)
		kunit_skip(test, "target alloc fail");
	for (i = 0; i < sz_old_ranges; i++) {
		r = damon_new_region(old_ranges[i].start, old_ranges[i].end);
		if (!r) {
			damon_destroy_target(t, NULL);
			kunit_skip(test, "%d-th r alloc fail\n", i);
		}
		damon_add_region(r, t);
	}

	damon_set_regions(t, new_ranges, sz_new_ranges, min_region_sz);

	KUNIT_EXPECT_EQ(test, damon_nr_regions(t), sz_expect_ranges);
	if (damon_nr_regions(t) != sz_expect_ranges) {
		damon_destroy_target(t, NULL);
		return;
	}
	i = 0;
	damon_for_each_region(r, t) {
		KUNIT_EXPECT_EQ(test, r->ar.start, expect_ranges[i].start);
		KUNIT_EXPECT_EQ(test, r->ar.end, expect_ranges[i++].end);
	}

	damon_destroy_target(t, NULL);
}

static void damon_test_set_regions(struct kunit *test)
{
	/* Initial build up on empty target. */
	damon_test_set_regions_for(test,
			(struct damon_addr_range[]){}, 0,
			(struct damon_addr_range[]){
			{.start = 5, .end = 15},
			{.start = 15, .end = 25},
			}, 2,
			1,
			(struct damon_addr_range[]){
			{.start = 5, .end = 15},
			{.start = 15, .end = 25},
			}, 2);
	/* Un-intersecting regions should be removed. */
	damon_test_set_regions_for(test,
			(struct damon_addr_range[]){
			{.start = 4, .end = 16},
			{.start = 24, .end = 32},
			}, 2,
			(struct damon_addr_range[]){
			{.start = 18, .end = 23},
			}, 1,
			1,
			(struct damon_addr_range[]){
			{.start = 18, .end = 23},
			}, 1);
	/*
	 * Holes should be filled up with new regions.
	 *
	 * old:       [4,   16)        [24,     32)
	 * new:         [8,                 28)
	 * expect:      [8, 16)[16,24),[24, 28)
	 */
	damon_test_set_regions_for(test,
			(struct damon_addr_range[]){
			{.start = 4, .end = 16},
			{.start = 24, .end = 32},
			}, 2,
			(struct damon_addr_range[]){
			{.start = 8, .end = 28},
			}, 1,
			1,
			(struct damon_addr_range[]){
			{.start = 8, .end = 16},
			{.start = 16, .end = 24},
			{.start = 24, .end = 28},
			}, 3);
	/*
	 * New regions should be able to be appended.
	 *
	 * old:       [0, 4)[4,    17)
	 * new:       [0,       15)     [25, 40)
	 * expect:    [0, 4)[4, 15)     [25, 40)
	 */
	damon_test_set_regions_for(test,
			(struct damon_addr_range[]){
			{.start = 0, .end = 4},
			{.start = 4, .end = 17},
			}, 2,
			(struct damon_addr_range[]){
			{.start = 0, .end = 15},
			{.start = 25, .end = 40},
			}, 2,
			1,
			(struct damon_addr_range[]){
			{.start = 0, .end = 4},
			{.start = 4, .end = 15},
			{.start = 25, .end = 40},
			}, 3);
	/*
	 * New regions should be able to be inserted.
	 *
	 * old:       [0, 4)                      [42,    52)
	 * new:       [0,       15)     [25, 40)    [44, 50)
	 * expect:    [0,       15)     [25, 40)    [44, 50)
	 */
	damon_test_set_regions_for(test,
			(struct damon_addr_range[]){
			{.start = 0, .end = 4},
			{.start = 42, .end = 52},
			}, 2,
			(struct damon_addr_range[]){
			{.start = 0, .end = 15},
			{.start = 25, .end = 40},
			{.start = 44, .end = 50},
			}, 3,
			1,
			(struct damon_addr_range[]){
			{.start = 0, .end = 15},
			{.start = 25, .end = 40},
			{.start = 44, .end = 50},
			}, 3);
}

static void damon_test_update_monitoring_result(struct kunit *test)
{
	struct damon_attrs old_attrs = {
		.sample_interval = 10, .aggr_interval = 1000,};
	struct damon_attrs new_attrs;
	struct damon_region *r = damon_new_region(3, 7);
	struct damon_ctx *ctx;

	if (!r)
		kunit_skip(test, "region alloc fail");
	ctx = damon_new_ctx();
	if (!ctx) {
		damon_free_region(r);
		kunit_skip(test, "ctx alloc fail");
	}

	r->nr_accesses = 15;
	r->age = 20;

	new_attrs = (struct damon_attrs){
		.sample_interval = 100, .aggr_interval = 10000,};
	damon_update_monitoring_result(r, &old_attrs, &new_attrs, false, ctx);
	KUNIT_EXPECT_EQ(test, r->nr_accesses, 15);
	KUNIT_EXPECT_EQ(test, r->age, 2);

	new_attrs = (struct damon_attrs){
		.sample_interval = 1, .aggr_interval = 1000};
	damon_update_monitoring_result(r, &old_attrs, &new_attrs, false, ctx);
	KUNIT_EXPECT_EQ(test, r->nr_accesses, 150);
	KUNIT_EXPECT_EQ(test, r->age, 2);

	new_attrs = (struct damon_attrs){
		.sample_interval = 1, .aggr_interval = 100};
	damon_update_monitoring_result(r, &old_attrs, &new_attrs, false, ctx);
	KUNIT_EXPECT_EQ(test, r->nr_accesses, 150);
	KUNIT_EXPECT_EQ(test, r->age, 20);

	damon_free_region(r);
	damon_destroy_ctx(ctx);
}

static void damon_test_set_attrs(struct kunit *test)
{
	struct damon_ctx *c = damon_new_ctx();
	struct damon_attrs valid_attrs = {
		.min_nr_regions = 10, .max_nr_regions = 1000,
		.sample_interval = 5000, .aggr_interval = 100000,};
	struct damon_attrs invalid_attrs;

	if (!c)
		kunit_skip(test, "ctx alloc fail");

	KUNIT_EXPECT_EQ(test, damon_set_attrs(c, &valid_attrs), 0);

	invalid_attrs = valid_attrs;
	invalid_attrs.min_nr_regions = 1;
	KUNIT_EXPECT_EQ(test, damon_set_attrs(c, &invalid_attrs), -EINVAL);

	invalid_attrs = valid_attrs;
	invalid_attrs.max_nr_regions = 9;
	KUNIT_EXPECT_EQ(test, damon_set_attrs(c, &invalid_attrs), -EINVAL);

	invalid_attrs = valid_attrs;
	invalid_attrs.aggr_interval = 4999;
	KUNIT_EXPECT_EQ(test, damon_set_attrs(c, &invalid_attrs), -EINVAL);

	damon_destroy_ctx(c);
}

static void damon_test_mvsum(struct kunit *test)
{
	unsigned long input_expects[] = {
		/* current value, last value, remaining window (bp) */
		0, 49, 10000, 49,	/* 0 + 49 * 1 */
		3, 10, 7000, 10,	/* 3 + 10 * 0.7 */
		3, 10, 5000, 8,		/* 3 + 10 * 0.5 */
		32, 100, 1000, 42,	/* 32 + 100 * 0.1 */
		42, 49, 0, 42,		/* 42 + 49 * 0 */
	};

	int i;

	for (i = 0; i < ARRAY_SIZE(input_expects); i += 4) {
		unsigned long current_nr = input_expects[i];
		unsigned long last_nr = input_expects[i + 1];
		unsigned long left_window_bp = input_expects[i + 2];
		unsigned long expect = input_expects[i + 3];

		KUNIT_EXPECT_EQ(test, damon_mvsum(current_nr, last_nr,
					left_window_bp), expect);
	}
}

/*
 * Test damon_nr_accesses_mvsum(), which wraps damon_mvsum() with the
 * monitoring intervals of the context.  With a sample interval of 1 and an
 * aggregation interval of 10, an aggregation window is 10 sample intervals
 * long.  Each row below specifies the passed sample intervals, the next
 * aggregation time in sample intervals, the current and last nr_accesses of a
 * region, and the expected return value.
 */
static void damon_test_nr_accesses_mvsum(struct kunit *test)
{
	unsigned long input_expects[] = {
		/* passed, next_aggr, nr_accesses, last_nr_accesses, expect */
		0, 10, 5, 3, 3,		/* full window left, unreset */
		0, 10, 0, 7, 7,		/* full window left, reset */
		5, 10, 3, 10, 8,	/* half window left */
		8, 10, 3, 10, 5,	/* 20% window left */
		10, 10, 42, 49, 42,	/* no window left */
	};
	struct damon_ctx *c = damon_new_ctx();
	struct damon_region *r;
	int i;

	if (!c)
		kunit_skip(test, "ctx alloc fail");

	r = damon_new_region(0, 4096);
	if (!r) {
		damon_destroy_ctx(c);
		kunit_skip(test, "region alloc fail");
	}

	c->attrs.sample_interval = 1;
	c->attrs.aggr_interval = 10;

	for (i = 0; i < ARRAY_SIZE(input_expects); i += 5) {
		c->passed_sample_intervals = input_expects[i];
		c->next_aggregation_sis = input_expects[i + 1];
		r->nr_accesses = input_expects[i + 2];
		r->last_nr_accesses = input_expects[i + 3];

		KUNIT_EXPECT_EQ(test, (unsigned int)input_expects[i + 4],
				damon_nr_accesses_mvsum(r, c));
	}

	damon_free_region(r);
	damon_destroy_ctx(c);
}

static void damos_test_new_filter(struct kunit *test)
{
	struct damos_filter *filter;

	filter = damos_new_filter(DAMOS_FILTER_TYPE_ANON, true, false);
	if (!filter)
		kunit_skip(test, "filter alloc fail");
	KUNIT_EXPECT_EQ(test, filter->type, DAMOS_FILTER_TYPE_ANON);
	KUNIT_EXPECT_EQ(test, filter->matching, true);
	KUNIT_EXPECT_PTR_EQ(test, filter->list.prev, &filter->list);
	KUNIT_EXPECT_PTR_EQ(test, filter->list.next, &filter->list);
	damos_destroy_filter(filter);
}

static void damos_test_commit_quota_goal_for(struct kunit *test,
		struct damos_quota_goal *dst,
		struct damos_quota_goal *src)
{
	u64 dst_last_psi_total = 0;

	if (dst->metric == DAMOS_QUOTA_SOME_MEM_PSI_US)
		dst_last_psi_total = dst->last_psi_total;
	damos_commit_quota_goal(dst, src);

	KUNIT_EXPECT_EQ(test, dst->metric, src->metric);
	KUNIT_EXPECT_EQ(test, dst->target_value, src->target_value);
	if (src->metric == DAMOS_QUOTA_USER_INPUT)
		KUNIT_EXPECT_EQ(test, dst->current_value, src->current_value);
	if (dst_last_psi_total && src->metric == DAMOS_QUOTA_SOME_MEM_PSI_US)
		KUNIT_EXPECT_EQ(test, dst->last_psi_total, dst_last_psi_total);
	switch (dst->metric) {
	case DAMOS_QUOTA_NODE_MEM_USED_BP:
	case DAMOS_QUOTA_NODE_MEM_FREE_BP:
		KUNIT_EXPECT_EQ(test, dst->nid, src->nid);
		break;
	case DAMOS_QUOTA_NODE_MEMCG_USED_BP:
	case DAMOS_QUOTA_NODE_MEMCG_FREE_BP:
		KUNIT_EXPECT_EQ(test, dst->nid, src->nid);
		KUNIT_EXPECT_EQ(test, dst->memcg_id, src->memcg_id);
		break;
	default:
		break;
	}
}

static void damos_test_commit_quota_goal(struct kunit *test)
{
	struct damos_quota_goal dst = {
		.metric = DAMOS_QUOTA_SOME_MEM_PSI_US,
		.target_value = 1000,
		.current_value = 123,
		.last_psi_total = 456,
	};

	damos_test_commit_quota_goal_for(test, &dst,
			&(struct damos_quota_goal){
			.metric = DAMOS_QUOTA_USER_INPUT,
			.target_value = 789,
			.current_value = 12});
	damos_test_commit_quota_goal_for(test, &dst,
			&(struct damos_quota_goal){
			.metric = DAMOS_QUOTA_NODE_MEM_FREE_BP,
			.target_value = 345,
			.current_value = 678,
			.nid = 9,
			});
	damos_test_commit_quota_goal_for(test, &dst,
			&(struct damos_quota_goal){
			.metric = DAMOS_QUOTA_NODE_MEM_USED_BP,
			.target_value = 12,
			.current_value = 345,
			.nid = 6,
			});
	damos_test_commit_quota_goal_for(test, &dst,
			&(struct damos_quota_goal){
			.metric = DAMOS_QUOTA_NODE_MEMCG_USED_BP,
			.target_value = 456,
			.current_value = 567,
			.nid = 6,
			.memcg_id = 7,
			});
	damos_test_commit_quota_goal_for(test, &dst,
			&(struct damos_quota_goal){
			.metric = DAMOS_QUOTA_NODE_MEMCG_FREE_BP,
			.target_value = 890,
			.current_value = 901,
			.nid = 10,
			.memcg_id = 1,
			});
	damos_test_commit_quota_goal_for(test, &dst,
			&(struct damos_quota_goal) {
			.metric = DAMOS_QUOTA_SOME_MEM_PSI_US,
			.target_value = 234,
			.current_value = 345,
			.last_psi_total = 567,
			});
}

static void damos_test_commit_quota_goals_for(struct kunit *test,
		struct damos_quota_goal *dst_goals, int nr_dst_goals,
		struct damos_quota_goal *src_goals, int nr_src_goals)
{
	struct damos_quota dst, src;
	struct damos_quota_goal *goal, *next;
	bool skip = true;
	int i;
	int nr_dst = 0, nr_src = 0;

	INIT_LIST_HEAD(&dst.goals);
	INIT_LIST_HEAD(&src.goals);

	for (i = 0; i < nr_dst_goals; i++) {
		/*
		 * When nr_src_goals is smaller than dst_goals,
		 * damos_commit_quota_goals() will kfree() the dst goals.
		 * Make it kfree()-able.
		 */
		goal = damos_new_quota_goal(dst_goals[i].metric,
				dst_goals[i].target_value);
		if (!goal)
			goto out;
		damos_add_quota_goal(&dst, goal);
	}
	skip = false;
	for (i = 0; i < nr_src_goals; i++)
		damos_add_quota_goal(&src, &src_goals[i]);

	damos_commit_quota_goals(&dst, &src);

	damos_for_each_quota_goal(goal, &dst)
		nr_dst++;
	damos_for_each_quota_goal(goal, &src)
		nr_src++;
	KUNIT_EXPECT_EQ(test, nr_dst, nr_src);
	if (nr_dst != nr_src)
		goto out;

	i = 0;
	damos_for_each_quota_goal(goal, (&dst)) {
		KUNIT_EXPECT_EQ(test, goal->metric, src_goals[i].metric);
		KUNIT_EXPECT_EQ(test, goal->target_value,
				src_goals[i++].target_value);
	}
	KUNIT_EXPECT_EQ(test, i, nr_src_goals);

out:
	damos_for_each_quota_goal_safe(goal, next, (&dst))
		damos_destroy_quota_goal(goal);
	if (skip)
		kunit_skip(test, "goal alloc fail");
}

static void damos_test_commit_quota_goals(struct kunit *test)
{
	damos_test_commit_quota_goals_for(test,
			(struct damos_quota_goal[]){}, 0,
			(struct damos_quota_goal[]){
				{
				.metric = DAMOS_QUOTA_USER_INPUT,
				.target_value = 123,
				},
			}, 1);
	damos_test_commit_quota_goals_for(test,
			(struct damos_quota_goal[]){
				{
				.metric = DAMOS_QUOTA_USER_INPUT,
				.target_value = 234,
				},

			}, 1,
			(struct damos_quota_goal[]){
				{
				.metric = DAMOS_QUOTA_USER_INPUT,
				.target_value = 345,
				},
			}, 1);
	damos_test_commit_quota_goals_for(test,
			(struct damos_quota_goal[]){
				{
				.metric = DAMOS_QUOTA_USER_INPUT,
				.target_value = 456,
				},

			}, 1,
			(struct damos_quota_goal[]){}, 0);
}

static void damos_test_commit_quota(struct kunit *test)
{
	struct damos_quota dst = {
		.reset_interval = 1,
		.ms = 2,
		.sz = 3,
		.goal_tuner = DAMOS_QUOTA_GOAL_TUNER_CONSIST,
		.fail_charge_num = 2,
		.fail_charge_denom = 3,
		.weight_sz = 4,
		.weight_nr_accesses = 5,
		.weight_age = 6,
	};
	struct damos_quota src = {
		.reset_interval = 7,
		.ms = 8,
		.sz = 9,
		.goal_tuner = DAMOS_QUOTA_GOAL_TUNER_TEMPORAL,
		.fail_charge_num = 1,
		.fail_charge_denom = 1024,
		.weight_sz = 10,
		.weight_nr_accesses = 11,
		.weight_age = 12,
	};

	INIT_LIST_HEAD(&dst.goals);
	INIT_LIST_HEAD(&src.goals);

	damos_commit_quota(&dst, &src);

	KUNIT_EXPECT_EQ(test, dst.reset_interval, src.reset_interval);
	KUNIT_EXPECT_EQ(test, dst.ms, src.ms);
	KUNIT_EXPECT_EQ(test, dst.sz, src.sz);
	KUNIT_EXPECT_EQ(test, dst.goal_tuner, src.goal_tuner);
	KUNIT_EXPECT_EQ(test, dst.fail_charge_num, src.fail_charge_num);
	KUNIT_EXPECT_EQ(test, dst.fail_charge_denom, src.fail_charge_denom);
	KUNIT_EXPECT_EQ(test, dst.weight_sz, src.weight_sz);
	KUNIT_EXPECT_EQ(test, dst.weight_nr_accesses, src.weight_nr_accesses);
	KUNIT_EXPECT_EQ(test, dst.weight_age, src.weight_age);
}

static int damos_test_help_dests_setup(struct damos_migrate_dests *dests,
		unsigned int *node_id_arr, unsigned int *weight_arr,
		size_t nr_dests)
{
	size_t i;

	dests->node_id_arr = kmalloc_objs(*dests->node_id_arr, nr_dests);
	if (!dests->node_id_arr)
		return -ENOMEM;
	dests->weight_arr = kmalloc_objs(*dests->weight_arr, nr_dests);
	if (!dests->weight_arr) {
		kfree(dests->node_id_arr);
		dests->node_id_arr = NULL;
		return -ENOMEM;
	}

	for (i = 0; i < nr_dests; i++) {
		dests->node_id_arr[i] = node_id_arr[i];
		dests->weight_arr[i] = weight_arr[i];
	}
	dests->nr_dests = nr_dests;
	return 0;
}

static void damos_test_help_dests_free(struct damos_migrate_dests *dests)
{
	kfree(dests->node_id_arr);
	kfree(dests->weight_arr);
}

static void damos_test_commit_dests_for(struct kunit *test,
		unsigned int *dst_node_id_arr, unsigned int *dst_weight_arr,
		size_t dst_nr_dests,
		unsigned int *src_node_id_arr, unsigned int *src_weight_arr,
		size_t src_nr_dests)
{
	struct damos_migrate_dests dst = {}, src = {};
	int i, err;
	bool skip = true;

	err = damos_test_help_dests_setup(&dst, dst_node_id_arr,
			dst_weight_arr, dst_nr_dests);
	if (err)
		kunit_skip(test, "dests setup fail");
	err = damos_test_help_dests_setup(&src, src_node_id_arr,
			src_weight_arr, src_nr_dests);
	if (err) {
		damos_test_help_dests_free(&dst);
		kunit_skip(test, "src setup fail");
	}
	err = damos_commit_dests(&dst, &src);
	if (err)
		goto out;
	skip = false;

	KUNIT_EXPECT_EQ(test, dst.nr_dests, src_nr_dests);
	if (dst.nr_dests != src_nr_dests)
		goto out;
	for (i = 0; i < dst.nr_dests; i++) {
		KUNIT_EXPECT_EQ(test, dst.node_id_arr[i], src_node_id_arr[i]);
		KUNIT_EXPECT_EQ(test, dst.weight_arr[i], src_weight_arr[i]);
	}

out:
	damos_test_help_dests_free(&dst);
	damos_test_help_dests_free(&src);
	if (skip)
		kunit_skip(test, "skip");
}

static void damos_test_commit_dests(struct kunit *test)
{
	damos_test_commit_dests_for(test,
			(unsigned int[]){1, 2, 3}, (unsigned int[]){2, 3, 4},
			3,
			(unsigned int[]){4, 5, 6}, (unsigned int[]){5, 6, 7},
			3);
	damos_test_commit_dests_for(test,
			(unsigned int[]){1, 2}, (unsigned int[]){2, 3},
			2,
			(unsigned int[]){4, 5, 6}, (unsigned int[]){5, 6, 7},
			3);
	damos_test_commit_dests_for(test,
			NULL, NULL, 0,
			(unsigned int[]){4, 5, 6}, (unsigned int[]){5, 6, 7},
			3);
	damos_test_commit_dests_for(test,
			(unsigned int[]){1, 2, 3}, (unsigned int[]){2, 3, 4},
			3,
			(unsigned int[]){4, 5}, (unsigned int[]){5, 6}, 2);
	damos_test_commit_dests_for(test,
			(unsigned int[]){1, 2, 3}, (unsigned int[]){2, 3, 4},
			3,
			NULL, NULL, 0);
}

static void damos_test_commit_filter_for(struct kunit *test,
		struct damos_filter *dst, struct damos_filter *src)
{
	damos_commit_filter(dst, src);
	KUNIT_EXPECT_EQ(test, dst->type, src->type);
	KUNIT_EXPECT_EQ(test, dst->matching, src->matching);
	KUNIT_EXPECT_EQ(test, dst->allow, src->allow);
	switch (src->type) {
	case DAMOS_FILTER_TYPE_MEMCG:
		KUNIT_EXPECT_EQ(test, dst->memcg_id, src->memcg_id);
		break;
	case DAMOS_FILTER_TYPE_ADDR:
		KUNIT_EXPECT_EQ(test, dst->addr_range.start,
				src->addr_range.start);
		KUNIT_EXPECT_EQ(test, dst->addr_range.end,
				src->addr_range.end);
		break;
	case DAMOS_FILTER_TYPE_TARGET:
		KUNIT_EXPECT_EQ(test, dst->target_idx, src->target_idx);
		break;
	case DAMOS_FILTER_TYPE_HUGEPAGE_SIZE:
		KUNIT_EXPECT_EQ(test, dst->sz_range.min, src->sz_range.min);
		KUNIT_EXPECT_EQ(test, dst->sz_range.max, src->sz_range.max);
		break;
	default:
		break;
	}
}

static void damos_test_commit_filter(struct kunit *test)
{
	struct damos_filter dst = {
		.type = DAMOS_FILTER_TYPE_ACTIVE,
		.matching = false,
		.allow = false,
	};

	damos_test_commit_filter_for(test, &dst,
			&(struct damos_filter){
			.type = DAMOS_FILTER_TYPE_ANON,
			.matching = true,
			.allow = true,
			});
	damos_test_commit_filter_for(test, &dst,
			&(struct damos_filter){
			.type = DAMOS_FILTER_TYPE_MEMCG,
			.matching = false,
			.allow = false,
			.memcg_id = 123,
			});
	damos_test_commit_filter_for(test, &dst,
			&(struct damos_filter){
			.type = DAMOS_FILTER_TYPE_YOUNG,
			.matching = true,
			.allow = true,
			});
	damos_test_commit_filter_for(test, &dst,
			&(struct damos_filter){
			.type = DAMOS_FILTER_TYPE_HUGEPAGE_SIZE,
			.matching = false,
			.allow = false,
			.sz_range = {.min = 234, .max = 345},
			});
	damos_test_commit_filter_for(test, &dst,
			&(struct damos_filter){
			.type = DAMOS_FILTER_TYPE_UNMAPPED,
			.matching = true,
			.allow = true,
			});
	damos_test_commit_filter_for(test, &dst,
			&(struct damos_filter){
			.type = DAMOS_FILTER_TYPE_ADDR,
			.matching = false,
			.allow = false,
			.addr_range = {.start = 456, .end = 567},
			});
	damos_test_commit_filter_for(test, &dst,
			&(struct damos_filter){
			.type = DAMOS_FILTER_TYPE_TARGET,
			.matching = true,
			.allow = true,
			.target_idx = 6,
			});
}

static void damos_test_help_initailize_scheme(struct damos *scheme)
{
	INIT_LIST_HEAD(&scheme->quota.goals);
	INIT_LIST_HEAD(&scheme->core_filters);
	INIT_LIST_HEAD(&scheme->ops_filters);
}

static void damos_test_commit_for(struct kunit *test, struct damos *dst,
		struct damos *src)
{
	int err;

	damos_test_help_initailize_scheme(dst);
	damos_test_help_initailize_scheme(src);

	err = damos_commit(dst, src);
	if (err)
		kunit_skip(test, "damos_commit fail");

	KUNIT_EXPECT_EQ(test, dst->pattern.min_sz_region,
			src->pattern.min_sz_region);
	KUNIT_EXPECT_EQ(test, dst->pattern.max_sz_region,
			src->pattern.max_sz_region);
	KUNIT_EXPECT_EQ(test, dst->pattern.min_nr_accesses,
			src->pattern.min_nr_accesses);
	KUNIT_EXPECT_EQ(test, dst->pattern.max_nr_accesses,
			src->pattern.max_nr_accesses);
	KUNIT_EXPECT_EQ(test, dst->pattern.min_age_region,
			src->pattern.min_age_region);
	KUNIT_EXPECT_EQ(test, dst->pattern.max_age_region,
			src->pattern.max_age_region);

	KUNIT_EXPECT_EQ(test, dst->action, src->action);
	KUNIT_EXPECT_EQ(test, dst->apply_interval_us, src->apply_interval_us);

	KUNIT_EXPECT_EQ(test, dst->wmarks.metric, src->wmarks.metric);
	KUNIT_EXPECT_EQ(test, dst->wmarks.interval, src->wmarks.interval);
	KUNIT_EXPECT_EQ(test, dst->wmarks.high, src->wmarks.high);
	KUNIT_EXPECT_EQ(test, dst->wmarks.mid, src->wmarks.mid);
	KUNIT_EXPECT_EQ(test, dst->wmarks.low, src->wmarks.low);

	switch (src->action) {
	case DAMOS_MIGRATE_COLD:
	case DAMOS_MIGRATE_HOT:
		KUNIT_EXPECT_EQ(test, dst->target_nid, src->target_nid);
		break;
	default:
		break;
	}
}

static void damos_test_commit_pageout(struct kunit *test)
{
	damos_test_commit_for(test,
			&(struct damos){
				.pattern = (struct damos_access_pattern){
					1, 2, 3, 4, 5, 6},
				.action = DAMOS_PAGEOUT,
				.apply_interval_us = 1000000,
				.wmarks = (struct damos_watermarks){
					DAMOS_WMARK_FREE_MEM_RATE,
					900, 100, 50},
			},
			&(struct damos){
				.pattern = (struct damos_access_pattern){
					2, 3, 4, 5, 6, 7},
				.action = DAMOS_PAGEOUT,
				.apply_interval_us = 2000000,
				.wmarks = (struct damos_watermarks){
					DAMOS_WMARK_FREE_MEM_RATE,
					800, 50, 30},
			});
}

static void damos_test_commit_migrate_hot(struct kunit *test)
{
	damos_test_commit_for(test,
			&(struct damos){
				.pattern = (struct damos_access_pattern){
					1, 2, 3, 4, 5, 6},
				.action = DAMOS_PAGEOUT,
				.apply_interval_us = 1000000,
				.wmarks = (struct damos_watermarks){
					DAMOS_WMARK_FREE_MEM_RATE,
					900, 100, 50},
			},
			&(struct damos){
				.pattern = (struct damos_access_pattern){
					2, 3, 4, 5, 6, 7},
				.action = DAMOS_MIGRATE_HOT,
				.apply_interval_us = 2000000,
				.target_nid = 5,
			});
}

static struct damon_target *damon_test_help_setup_target(
		unsigned long region_start_end[][2], int nr_regions)
{
	struct damon_target *t;
	struct damon_region *r;
	int i;

	t = damon_new_target();
	if (!t)
		return NULL;
	for (i = 0; i < nr_regions; i++) {
		r = damon_new_region(region_start_end[i][0],
				region_start_end[i][1]);
		if (!r) {
			damon_free_target(t);
			return NULL;
		}
		damon_add_region(r, t);
	}
	return t;
}

static void damon_test_commit_target_regions_for(struct kunit *test,
		unsigned long dst_start_end[][2], int nr_dst_regions,
		unsigned long src_start_end[][2], int nr_src_regions,
		unsigned long expect_start_end[][2], int nr_expect_regions)
{
	struct damon_target *dst_target, *src_target;
	struct damon_region *r;
	int i;

	dst_target = damon_test_help_setup_target(dst_start_end, nr_dst_regions);
	if (!dst_target)
		kunit_skip(test, "dst target setup fail");
	src_target = damon_test_help_setup_target(src_start_end, nr_src_regions);
	if (!src_target) {
		damon_free_target(dst_target);
		kunit_skip(test, "src target setup fail");
	}
	damon_commit_target_regions(dst_target, src_target, 1);

	KUNIT_EXPECT_EQ(test, damon_nr_regions(dst_target), nr_expect_regions);
	if (damon_nr_regions(dst_target) != nr_expect_regions)
		goto out;

	i = 0;
	damon_for_each_region(r, dst_target) {
		KUNIT_EXPECT_EQ(test, r->ar.start, expect_start_end[i][0]);
		KUNIT_EXPECT_EQ(test, r->ar.end, expect_start_end[i][1]);
		i++;
	}

out:
	damon_free_target(dst_target);
	damon_free_target(src_target);
}

static void damon_test_commit_target_regions(struct kunit *test)
{
	damon_test_commit_target_regions_for(test,
			(unsigned long[][2]) {{3, 8}, {8, 10}}, 2,
			(unsigned long[][2]) {{4, 6}}, 1,
			(unsigned long[][2]) {{4, 6}}, 1);
	damon_test_commit_target_regions_for(test,
			(unsigned long[][2]) {{3, 8}, {8, 10}}, 2,
			(unsigned long[][2]) {}, 0,
			(unsigned long[][2]) {{3, 8}, {8, 10}}, 2);
}

static void damon_test_commit_ctx(struct kunit *test)
{
	struct damon_ctx *src, *dst;

	src = damon_new_ctx();
	if (!src)
		kunit_skip(test, "src alloc fail");
	dst = damon_new_ctx();
	if (!dst) {
		damon_destroy_ctx(src);
		kunit_skip(test, "dst alloc fail");
	}
	/* Only power of two min_region_sz is allowed. */
	src->min_region_sz = 4096;
	KUNIT_EXPECT_EQ(test, damon_commit_ctx(dst, src), 0);
	src->min_region_sz = 4095;
	KUNIT_EXPECT_EQ(test, damon_commit_ctx(dst, src), -EINVAL);
	src->min_region_sz = 4096;
	src->pause = true;
	KUNIT_EXPECT_EQ(test, damon_commit_ctx(dst, src), 0);
	KUNIT_EXPECT_TRUE(test, dst->pause);
	damon_destroy_ctx(src);
	damon_destroy_ctx(dst);
}

static void damos_test_filter_out(struct kunit *test)
{
	struct damon_target *t;
	struct damon_region *r, *r2;
	struct damos_filter *f;

	f = damos_new_filter(DAMOS_FILTER_TYPE_ADDR, true, false);
	if (!f)
		kunit_skip(test, "filter alloc fail");
	f->addr_range = (struct damon_addr_range){.start = 2, .end = 6};

	t = damon_new_target();
	if (!t) {
		damos_destroy_filter(f);
		kunit_skip(test, "target alloc fail");
	}
	r = damon_new_region(3, 5);
	if (!r) {
		damos_destroy_filter(f);
		damon_free_target(t);
		kunit_skip(test, "region alloc fail");
	}
	damon_add_region(r, t);

	/* region in the range */
	KUNIT_EXPECT_TRUE(test, damos_filter_match(NULL, t, r, f, 1));
	KUNIT_EXPECT_EQ(test, damon_nr_regions(t), 1);

	/* region before the range */
	r->ar.start = 1;
	r->ar.end = 2;
	KUNIT_EXPECT_FALSE(test,
			damos_filter_match(NULL, t, r, f, 1));
	KUNIT_EXPECT_EQ(test, damon_nr_regions(t), 1);

	/* region after the range */
	r->ar.start = 6;
	r->ar.end = 8;
	KUNIT_EXPECT_FALSE(test,
			damos_filter_match(NULL, t, r, f, 1));
	KUNIT_EXPECT_EQ(test, damon_nr_regions(t), 1);

	/* region started before the range */
	r->ar.start = 1;
	r->ar.end = 4;
	KUNIT_EXPECT_FALSE(test, damos_filter_match(NULL, t, r, f, 1));
	/* filter should have split the region */
	KUNIT_EXPECT_EQ(test, r->ar.start, 1);
	KUNIT_EXPECT_EQ(test, r->ar.end, 2);
	KUNIT_EXPECT_EQ(test, damon_nr_regions(t), 2);
	if (damon_nr_regions(t) != 2)
		goto out;
	r2 = damon_next_region(r);
	KUNIT_EXPECT_EQ(test, r2->ar.start, 2);
	KUNIT_EXPECT_EQ(test, r2->ar.end, 4);
	damon_destroy_region(r2, t);

	/* region started in the range */
	r->ar.start = 2;
	r->ar.end = 8;
	KUNIT_EXPECT_TRUE(test,
			damos_filter_match(NULL, t, r, f, 1));
	/* filter should have split the region */
	KUNIT_EXPECT_EQ(test, r->ar.start, 2);
	KUNIT_EXPECT_EQ(test, r->ar.end, 6);
	KUNIT_EXPECT_EQ(test, damon_nr_regions(t), 2);
	if (damon_nr_regions(t) != 2)
		goto out;
	r2 = damon_next_region(r);
	KUNIT_EXPECT_EQ(test, r2->ar.start, 6);
	KUNIT_EXPECT_EQ(test, r2->ar.end, 8);
	damon_destroy_region(r2, t);

out:
	damon_free_target(t);
	damos_free_filter(f);
}

static void damon_test_feed_loop_next_input(struct kunit *test)
{
	unsigned long last_input = 900000, current_score = 200;

	/*
	 * If current score is lower than the goal, which is always 10,000
	 * (read the comment on damon_feed_loop_next_input()'s comment), next
	 * input should be higher than the last input.
	 */
	KUNIT_EXPECT_GT(test,
			damon_feed_loop_next_input(last_input, current_score),
			last_input);

	/*
	 * If current score is higher than the goal, next input should be lower
	 * than the last input.
	 */
	current_score = 250000000;
	KUNIT_EXPECT_LT(test,
			damon_feed_loop_next_input(last_input, current_score),
			last_input);

	/*
	 * The next input depends on the distance between the current score and
	 * the goal
	 */
	KUNIT_EXPECT_GT(test,
			damon_feed_loop_next_input(last_input, 200),
			damon_feed_loop_next_input(last_input, 2000));
}

static void damon_test_set_filters_default_reject(struct kunit *test)
{
	struct damos scheme;
	struct damos_filter *target_filter, *anon_filter;

	INIT_LIST_HEAD(&scheme.core_filters);
	INIT_LIST_HEAD(&scheme.ops_filters);

	damos_set_filters_default_reject(&scheme);
	/*
	 * No filter is installed.  Allow by default on both core and ops layer
	 * filtering stages, since there are no filters at all.
	 */
	KUNIT_EXPECT_EQ(test, scheme.core_filters_default_reject, false);
	KUNIT_EXPECT_EQ(test, scheme.ops_filters_default_reject, false);

	target_filter = damos_new_filter(DAMOS_FILTER_TYPE_TARGET, true, true);
	if (!target_filter)
		kunit_skip(test, "filter alloc fail");
	damos_add_filter(&scheme, target_filter);
	damos_set_filters_default_reject(&scheme);
	/*
	 * A core-handled allow-filter is installed.
	 * Reject by default on core layer filtering stage due to the last
	 * core-layer-filter's behavior.
	 * Allow by default on ops layer filtering stage due to the absence of
	 * ops layer filters.
	 */
	KUNIT_EXPECT_EQ(test, scheme.core_filters_default_reject, true);
	KUNIT_EXPECT_EQ(test, scheme.ops_filters_default_reject, false);

	target_filter->allow = false;
	damos_set_filters_default_reject(&scheme);
	/*
	 * A core-handled reject-filter is installed.
	 * Allow by default on core layer filtering stage due to the last
	 * core-layer-filter's behavior.
	 * Allow by default on ops layer filtering stage due to the absence of
	 * ops layer filters.
	 */
	KUNIT_EXPECT_EQ(test, scheme.core_filters_default_reject, false);
	KUNIT_EXPECT_EQ(test, scheme.ops_filters_default_reject, false);

	anon_filter = damos_new_filter(DAMOS_FILTER_TYPE_ANON, true, true);
	if (!anon_filter) {
		damos_free_filter(target_filter);
		kunit_skip(test, "anon_filter alloc fail");
	}
	damos_add_filter(&scheme, anon_filter);

	damos_set_filters_default_reject(&scheme);
	/*
	 * A core-handled reject-filter and ops-handled allow-filter are installed.
	 * Allow by default on core layer filtering stage due to the existence
	 * of the ops-handled filter.
	 * Reject by default on ops layer filtering stage due to the last
	 * ops-layer-filter's behavior.
	 */
	KUNIT_EXPECT_EQ(test, scheme.core_filters_default_reject, false);
	KUNIT_EXPECT_EQ(test, scheme.ops_filters_default_reject, true);

	target_filter->allow = true;
	damos_set_filters_default_reject(&scheme);
	/*
	 * A core-handled allow-filter and ops-handled allow-filter are
	 * installed.
	 * Allow by default on core layer filtering stage due to the existence
	 * of the ops-handled filter.
	 * Reject by default on ops layer filtering stage due to the last
	 * ops-layer-filter's behavior.
	 */
	KUNIT_EXPECT_EQ(test, scheme.core_filters_default_reject, false);
	KUNIT_EXPECT_EQ(test, scheme.ops_filters_default_reject, true);

	damos_free_filter(anon_filter);
	damos_free_filter(target_filter);
}

static void damon_test_apply_min_nr_regions_for(struct kunit *test,
		unsigned long sz_regions, unsigned long min_region_sz,
		unsigned long min_nr_regions,
		unsigned long max_region_sz_expect,
		unsigned long nr_regions_expect)
{
	struct damon_ctx *ctx;
	struct damon_target *t;
	struct damon_region *r;
	unsigned long max_region_size;

	ctx = damon_new_ctx();
	if (!ctx)
		kunit_skip(test, "ctx alloc fail\n");
	t = damon_new_target();
	if (!t) {
		damon_destroy_ctx(ctx);
		kunit_skip(test, "target alloc fail\n");
	}
	damon_add_target(ctx, t);
	r = damon_new_region(0, sz_regions);
	if (!r) {
		damon_destroy_ctx(ctx);
		kunit_skip(test, "region alloc fail\n");
	}
	damon_add_region(r, t);

	ctx->min_region_sz = min_region_sz;
	ctx->attrs.min_nr_regions = min_nr_regions;
	max_region_size = damon_apply_min_nr_regions(ctx);

	KUNIT_EXPECT_EQ(test, max_region_size, max_region_sz_expect);
	KUNIT_EXPECT_EQ(test, damon_nr_regions(t), nr_regions_expect);

	damon_destroy_ctx(ctx);
}

static void damon_test_apply_min_nr_regions(struct kunit *test)
{
	/* common, expected setup */
	damon_test_apply_min_nr_regions_for(test, 10, 1, 10, 1, 10);
	/* no zero size limit */
	damon_test_apply_min_nr_regions_for(test, 10, 1, 15, 1, 10);
	/* max size should be aligned by min_region_sz */
	damon_test_apply_min_nr_regions_for(test, 10, 2, 2, 6, 2);
	/*
	 * when min_nr_regions and min_region_sz conflicts, min_region_sz wins.
	 */
	damon_test_apply_min_nr_regions_for(test, 10, 2, 10, 2, 5);
}

static void damon_test_is_last_region(struct kunit *test)
{
	struct damon_region *r;
	struct damon_target *t;
	int i;

	t = damon_new_target();
	if (!t)
		kunit_skip(test, "target alloc fail\n");

	for (i = 0; i < 4; i++) {
		r = damon_new_region(i * 2, (i + 1) * 2);
		if (!r) {
			damon_free_target(t);
			kunit_skip(test, "region alloc %d fail\n", i);
		}
		damon_add_region(r, t);
		KUNIT_EXPECT_TRUE(test, damon_is_last_region(r, t));
	}
	damon_free_target(t);
}

/*
 * Verify that damos_walk() rejects new requests when
 * walk_control_obsolete is set.
 *
 * This tests the invariant introduced by:
 * commit 33c3f6c2b48c ("mm/damon/core: fix damos_walk() vs kdamond_fn() exit race")
 */
static void damon_test_walk_control_obsolete(struct kunit *test)
{
	struct damon_ctx *ctx;
	struct damos_walk_control control = {};
	int ret;

	ctx = damon_new_ctx();
	if (!ctx)
		kunit_skip(test, "ctx alloc fail");

	/* Simulate shutdown phase */
	ctx->walk_control_obsolete = true;

	ret = damos_walk(ctx, &control);

	KUNIT_EXPECT_EQ(test, ret, -ECANCELED);

	damon_destroy_ctx(ctx);
}

static void damon_test_rand(struct kunit *test)
{
	struct damon_ctx ctx;
	int i;

	prandom_seed_state(&ctx.rnd_state, get_random_u64());
	for (i = 0; i < 10000; i++) {
		unsigned long rnd = damon_rand(&ctx, 0, 10);

		KUNIT_EXPECT_GE(test, rnd, 0);
		KUNIT_EXPECT_LE(test, rnd, 9);
	}
}

#ifdef CONFIG_DAMON_OUTCOME_FEEDBACK
static int damon_test_outcome_stub_score(struct damon_ctx *c,
		struct damon_region *r, struct damos *s)
{
	return r->nr_accesses;
}

static void damon_test_outcome_quota_min_score_floor(struct kunit *test)
{
	const unsigned long esz = SZ_4M;
	const unsigned long hot_sz = 48 * SZ_1M;
	const unsigned long hole_end = hot_sz + SZ_512M;
	struct damon_region *r_hot, *r_hole, *r_warm;
	struct damon_target *t;
	struct damon_ctx *c;
	struct damos s = {
		.action = DAMOS_MIGRATE_HOT,
		.outcome_slot = 0,
		.pattern = {
			.min_sz_region = 0,
			.max_sz_region = ULONG_MAX,
			.min_nr_accesses = 0,
			.max_nr_accesses = UINT_MAX,
			.min_age_region = 0,
			.max_age_region = UINT_MAX,
		},
		.quota = {
			.sz = esz,
			.esz = esz,
			.reset_interval = 10000,
			.charged_from = jiffies,
			.total_charged_sz = 1,
		},
	};
	bool yield_weighted = IS_ENABLED(CONFIG_DAMON_OUTCOME_YIELD_HISTOGRAM) ||
		IS_ENABLED(CONFIG_DAMON_OUTCOME_M0_LASTZERO);

	INIT_LIST_HEAD(&s.core_filters);
	INIT_LIST_HEAD(&s.quota.goals);
	c = damon_new_ctx();
	KUNIT_ASSERT_NOT_NULL(test, c);
	c->regions_score_histogram = kunit_kcalloc(test, DAMOS_MAX_SCORE + 1,
			sizeof(*c->regions_score_histogram), GFP_KERNEL);
	KUNIT_EXPECT_NOT_NULL(test, c->regions_score_histogram);
	if (!c->regions_score_histogram)
		goto out_destroy_ctx;
	c->ops.get_scheme_score = damon_test_outcome_stub_score;
	c->passed_sample_intervals = 10;

	t = damon_new_target();
	KUNIT_EXPECT_NOT_NULL(test, t);
	if (!t)
		goto out_destroy_ctx;
	damon_add_target(c, t);
	r_hot = damon_new_region(0, hot_sz);
	KUNIT_EXPECT_NOT_NULL(test, r_hot);
	if (!r_hot)
		goto out_destroy_ctx;
	r_hot->nr_accesses = 80;
	r_hot->outcome[0].nr_obs = 2;
	r_hot->outcome[0].pass_bp = 0;
	damon_add_region(r_hot, t);
	r_hole = damon_new_region(hot_sz, hole_end);
	KUNIT_EXPECT_NOT_NULL(test, r_hole);
	if (!r_hole)
		goto out_destroy_ctx;
	r_hole->nr_accesses = 0;
	r_hole->outcome[0].nr_obs = 0;
	r_hole->outcome[0].pass_bp = 10000;
	damon_add_region(r_hole, t);

	/* 原始高分容量足够，降权后仍排除零分空洞。 */
	damos_adjust_quota(c, &s);
	KUNIT_EXPECT_EQ(test, s.quota.min_score, yield_weighted ? 1u : 80u);
	if (IS_ENABLED(CONFIG_DAMON_OUTCOME_BACKOFF)) {
		r_hot->outcome[0].backoff_until =
			c->passed_sample_intervals + 100;
		KUNIT_EXPECT_TRUE(test, damos_outcome_backed_off(c, r_hot, &s));
		KUNIT_EXPECT_EQ(test, damos_outcome_hist_sz(c, r_hot, &s), 0ul);
		damos_adjust_quota(c, &s);
		KUNIT_EXPECT_EQ(test, s.quota.min_score, 1u);
	}

	/* 中温区域的有效容量足够时，保留直方图算出的阈值。 */
	r_warm = damon_new_region(hole_end, hole_end + SZ_8M);
	KUNIT_EXPECT_NOT_NULL(test, r_warm);
	if (!r_warm)
		goto out_destroy_ctx;
	r_warm->nr_accesses = 20;
	r_warm->outcome[0].nr_obs = 1;
	r_warm->outcome[0].pass_bp = 10000;
	damon_add_region(r_warm, t);
	damos_adjust_quota(c, &s);
	KUNIT_EXPECT_EQ(test, s.quota.min_score,
			yield_weighted || IS_ENABLED(CONFIG_DAMON_OUTCOME_BACKOFF) ?
			20u : 80u);

	/* 原始非零分容量不足时，允许零分区域填补配额。 */
	damon_destroy_region(r_warm, t);
	r_hot->outcome[0].backoff_until = 0;
	r_hot->ar.end = SZ_2M;
	damos_adjust_quota(c, &s);
	KUNIT_EXPECT_EQ(test, s.quota.min_score, 0u);

	/* 非 owner scheme 仍使用原始容量。 */
	r_hot->ar.end = hot_sz;
	s.outcome_slot = DAMOS_OUTCOME_SLOT_NONE;
	damos_adjust_quota(c, &s);
	KUNIT_EXPECT_EQ(test, s.quota.min_score, 80u);

	/* 零有效配额和全零分同时出现时保留零分阈值。 */
	damon_destroy_region(r_hot, t);
	s.outcome_slot = 0;
	s.quota.sz = 1;
	s.quota.esz = 0;
	damos_adjust_quota(c, &s);
	KUNIT_EXPECT_EQ(test, s.quota.min_score, 0u);

out_destroy_ctx:
	/* 直方图的生命周期由 KUnit 管理。 */
	c->regions_score_histogram = NULL;
	damon_destroy_ctx(c);
}

static void damon_test_outcome_split_merge(struct kunit *test)
{
	struct damon_target *t;
	struct damon_region *r, *r2;

	t = damon_new_target();
	if (!t)
		kunit_skip(test, "target alloc fail");
	r = damon_new_region(0, 100);
	if (!r) {
		damon_free_target(t);
		kunit_skip(test, "region alloc fail");
	}
	KUNIT_EXPECT_EQ(test, r->outcome[0].pass_bp, 10000);
	KUNIT_EXPECT_EQ(test, r->outcome[0].nr_obs, 0);
	r->outcome[0].pass_bp = 2000;
	r->outcome[0].nr_obs = 3;
	r->outcome[0].zero_streak = 4;
	r->outcome[0].backoff_exp = 2;
	r->outcome[0].backoff_until = 500;
	damon_add_region(r, t);

	/* split：右侧完整继承 */
	damon_split_region_at(t, r, 25);
	r2 = damon_next_region(r);
	KUNIT_EXPECT_EQ(test, r2->outcome[0].pass_bp, 2000);
	KUNIT_EXPECT_EQ(test, r2->outcome[0].nr_obs, 3);
	KUNIT_EXPECT_EQ(test, r2->outcome[0].zero_streak, 4);
	KUNIT_EXPECT_EQ(test, r2->outcome[0].backoff_exp, 2);
	KUNIT_EXPECT_EQ(test, r2->outcome[0].backoff_until, 500ul);

	/* merge：pass 字节加权（I2），退避取 min（I3） */
	r->outcome[0].pass_bp = 10000;
	r->outcome[0].backoff_until = 0;
	r->outcome[0].backoff_exp = 0;
	r->outcome[0].zero_streak = 0;
	damon_merge_two_regions(t, r, r2);
	KUNIT_EXPECT_EQ(test, damon_nr_regions(t), 1u);
	/* (10000*25 + 2000*75) / 100 = 4000 */
	KUNIT_EXPECT_EQ(test, r->outcome[0].pass_bp, 4000);
	KUNIT_EXPECT_EQ(test, r->outcome[0].backoff_until, 0ul);
	KUNIT_EXPECT_EQ(test, r->outcome[0].backoff_exp, 0);
	KUNIT_EXPECT_EQ(test, r->outcome[0].zero_streak, 0);

	damon_free_target(t);
}

static void damon_test_outcome_fast_merge(struct kunit *test)
{
	struct damon_target *t = damon_new_target();
	struct damon_region *l, *r;

	if (!t)
		kunit_skip(test, "target alloc fail");
	l = damon_new_region(0, 200);
	r = damon_new_region(200, 600);
	if (!l || !r) {
		if (l)
			damon_free_region(l);
		if (r)
			damon_free_region(r);
		damon_free_target(t);
		kunit_skip(test, "region alloc fail");
	}
	l->outcome[0].pass_bp = 10000;
	l->outcome[0].nr_obs = 2;
	l->outcome[0].zero_streak = 0;
	l->outcome[0].backoff_exp = 0;
	l->outcome[0].backoff_until = 0;

	r->outcome[0].pass_bp = 2000;
	r->outcome[0].nr_obs = 4;
	r->outcome[0].zero_streak = 3;
	r->outcome[0].backoff_exp = 2;
	r->outcome[0].backoff_until = 800;

	l->outcome[1].pass_bp = 500;
	l->outcome[1].nr_obs = 3;
	l->outcome[1].zero_streak = 2;
	l->outcome[1].backoff_exp = 1;
	l->outcome[1].backoff_until = 300;
	l->outcome[1].flags = DAMOS_OUTCOME_F_COLD;

	r->outcome[1].pass_bp = 5000;
	r->outcome[1].nr_obs = 1;
	r->outcome[1].zero_streak = 5;
	r->outcome[1].backoff_exp = 3;
	r->outcome[1].backoff_until = 900;

	damon_add_region(l, t);
	damon_add_region(r, t);
	damon_merge_outcome_state(l, r);
	l->ar.end = r->ar.end;
	damon_destroy_region(r, t);

	/* 200*10000 + 400*2000 = 4666; 200*500 + 400*5000 = 3500 */
	KUNIT_EXPECT_EQ(test, l->outcome[0].pass_bp, 4666);
	KUNIT_EXPECT_EQ(test, l->outcome[0].backoff_until, 0ul);
	KUNIT_EXPECT_EQ(test, l->outcome[0].backoff_exp, 0);
	KUNIT_EXPECT_EQ(test, l->outcome[1].pass_bp, 3500);
	KUNIT_EXPECT_EQ(test, l->outcome[1].backoff_until, 300ul);
	KUNIT_EXPECT_EQ(test, l->outcome[1].backoff_exp, 1);
	KUNIT_EXPECT_EQ(test, l->outcome[1].zero_streak, 2);
	KUNIT_EXPECT_TRUE(test, !!(l->outcome[1].flags & DAMOS_OUTCOME_F_COLD));

	damon_free_target(t);
}

#ifdef CONFIG_DAMON_OUTCOME_YIELD_HISTOGRAM
static void damon_test_outcome_yield_histogram(struct kunit *test)
{
	struct damon_ctx *c = damon_new_ctx();
	struct damos s = {
		.action = DAMOS_MIGRATE_HOT,
		.outcome_slot = 0,
	};
	struct damon_region *r;
	unsigned long sz = 4096 * 100;

	if (!c)
		kunit_skip(test, "ctx alloc fail");
	r = damon_new_region(0, sz);
	if (!r) {
		damon_destroy_ctx(c);
		kunit_skip(test, "region alloc fail");
	}
	KUNIT_EXPECT_EQ(test, damos_outcome_hist_sz(c, r, &s), sz);

	r->outcome[0].nr_obs = 1;
	r->outcome[0].pass_bp = 0;
	KUNIT_EXPECT_EQ(test, damos_outcome_hist_sz(c, r, &s),
			c->min_region_sz);

	r->outcome[0].pass_bp = 2500;
	KUNIT_EXPECT_EQ(test, damos_outcome_hist_sz(c, r, &s), sz / 4);

	s.outcome_slot = DAMOS_OUTCOME_SLOT_NONE;
	KUNIT_EXPECT_EQ(test, damos_outcome_hist_sz(c, r, &s), sz);

	damon_free_region(r);
	damon_destroy_ctx(c);
}
#endif /* CONFIG_DAMON_OUTCOME_YIELD_HISTOGRAM */

#ifdef CONFIG_DAMON_OUTCOME_BACKOFF
static void damon_test_outcome_update_backoff(struct kunit *test)
{
	struct damon_ctx *c = damon_new_ctx();
	struct damos s = {
		.action = DAMOS_MIGRATE_HOT,
		.apply_interval_us = 100000,
		.outcome_slot = 0,
	};
	struct damon_region *r;
	unsigned long sz = 4096 * 16, apply_sis;
	int i;

	if (!c)
		kunit_skip(test, "ctx alloc fail");
	r = damon_new_region(0, sz);
	if (!r) {
		damon_destroy_ctx(c);
		kunit_skip(test, "region alloc fail");
	}
	c->attrs.sample_interval = 5000;
	c->passed_sample_intervals = 1000;
	apply_sis = 100000 / 5000;

	/* 首次观测直接取值 */
	damos_outcome_update(c, r, &s, sz, 0, 0);
	KUNIT_EXPECT_EQ(test, r->outcome[0].pass_bp, 0);
	KUNIT_EXPECT_EQ(test, r->outcome[0].zero_streak, 1);
	KUNIT_EXPECT_FALSE(test, damos_outcome_backed_off(c, r, &s));

	/* 第二次零产出进入退避 */
	damos_outcome_update(c, r, &s, sz, 0, 0);
	KUNIT_EXPECT_EQ(test, r->outcome[0].backoff_exp, 1);
	KUNIT_EXPECT_EQ(test, r->outcome[0].backoff_until,
			1000 + (apply_sis << 1));
	KUNIT_EXPECT_TRUE(test, damos_outcome_backed_off(c, r, &s));
	/* 退避中直方图有效大小为 0 */
	KUNIT_EXPECT_EQ(test, damos_outcome_hist_sz(c, r, &s), 0ul);

	/* R6：关闭 outcome_hist_skip_backoff 后，退避期仍参与直方图 */
	outcome_hist_skip_backoff = false;
	if (IS_ENABLED(CONFIG_DAMON_OUTCOME_M0_LASTZERO))
		KUNIT_EXPECT_EQ(test, damos_outcome_hist_sz(c, r, &s), 0ul);
	else if (IS_ENABLED(CONFIG_DAMON_OUTCOME_YIELD_HISTOGRAM))
		KUNIT_EXPECT_EQ(test, damos_outcome_hist_sz(c, r, &s),
				max(ALIGN(mult_frac(sz, outcome_floor_bp, 10000UL),
					c->min_region_sz), c->min_region_sz));
	else
		KUNIT_EXPECT_EQ(test, damos_outcome_hist_sz(c, r, &s), sz);
	outcome_hist_skip_backoff = true;

	/* 指数有界于 max_exp */
	for (i = 0; i < 20; i++)
		damos_outcome_update(c, r, &s, sz, 0, 0);
	KUNIT_EXPECT_EQ(test, r->outcome[0].backoff_exp, outcome_max_exp);
	KUNIT_EXPECT_EQ(test, r->outcome[0].backoff_until,
			1000 + (apply_sis << outcome_max_exp));

	/* TTL 到期后可再探测 */
	c->passed_sample_intervals = r->outcome[0].backoff_until;
	KUNIT_EXPECT_FALSE(test, damos_outcome_backed_off(c, r, &s));

	/* 一次成功完全复位，EWMA 向上恢复 */
	damos_outcome_update(c, r, &s, sz, sz, sz);
	KUNIT_EXPECT_EQ(test, r->outcome[0].backoff_exp, 0);
	KUNIT_EXPECT_EQ(test, r->outcome[0].zero_streak, 0);
	KUNIT_EXPECT_EQ(test, r->outcome[0].backoff_until, 0ul);
	KUNIT_EXPECT_EQ(test, r->outcome[0].pass_bp, 5000);
	for (i = 0; i < 3; i++)
		damos_outcome_update(c, r, &s, sz, sz, sz);
	KUNIT_EXPECT_GE(test, r->outcome[0].pass_bp, 9375);

	/* 非 owner scheme 不读写状态 */
	s.outcome_slot = DAMOS_OUTCOME_SLOT_NONE;
	damos_outcome_update(c, r, &s, sz, 0, 0);
	KUNIT_EXPECT_EQ(test, r->outcome[0].zero_streak, 0);
	KUNIT_EXPECT_EQ(test, damos_outcome_hist_sz(c, r, &s), sz);

	damon_free_region(r);
	damon_destroy_ctx(c);
}

static void damon_test_outcome_age_reset_mode(struct kunit *test)
{
	struct damon_target *t = damon_new_target();
	struct damon_region *r = damon_new_region(0, 100);
	unsigned int saved_mode = outcome_age_reset_mode;
	struct {
		unsigned int mode;
		unsigned int last_nr;
		unsigned int nr;
		bool expect_reset;
	} cases[] = {
		{0, 18, 12, false},
		{0, 0, 12, false},
		{1, 18, 12, false},
		{1, 12, 0, false},
		{1, 0, 12, true},
		{2, 18, 12, true},
	};
	int i;

	if (!t || !r) {
		if (r)
			damon_free_region(r);
		if (t)
			damon_free_target(t);
		kunit_skip(test, "target or region alloc fail");
	}
	damon_add_region(r, t);

	for (i = 0; i < ARRAY_SIZE(cases); i++) {
		outcome_age_reset_mode = cases[i].mode;
		r->last_nr_accesses = cases[i].last_nr;
		r->nr_accesses = cases[i].nr;
		r->nr_accesses_bp = cases[i].nr * 10000;
		r->age = 5;
		r->outcome[0].backoff_until = 500;
		r->outcome[0].backoff_exp = 2;
		r->outcome[0].zero_streak = 3;

		damon_merge_regions_of(t, 2, 1000, NULL, true);
		KUNIT_EXPECT_EQ(test, r->age, 0u);
		if (cases[i].expect_reset) {
			KUNIT_EXPECT_EQ(test, r->outcome[0].backoff_until, 0ul);
			KUNIT_EXPECT_EQ(test, r->outcome[0].backoff_exp, 0u);
			KUNIT_EXPECT_EQ(test, r->outcome[0].zero_streak, 0u);
		} else {
			KUNIT_EXPECT_EQ(test, r->outcome[0].backoff_until, 500ul);
			KUNIT_EXPECT_EQ(test, r->outcome[0].backoff_exp, 2u);
			KUNIT_EXPECT_EQ(test, r->outcome[0].zero_streak, 3u);
		}
	}

	outcome_age_reset_mode = saved_mode;
	damon_free_target(t);
}

static void damon_test_outcome_multi_scheme_slots(struct kunit *test)
{
	struct damon_ctx *c = damon_new_ctx();
	struct damon_ctx *src = damon_new_ctx();
	struct damon_target *t = damon_new_target();
	struct damon_region *r = damon_new_region(0, SZ_1M);
	struct damos_access_pattern pat = {
		.min_sz_region = 0,
		.max_sz_region = ULONG_MAX,
		.min_nr_accesses = 0,
		.max_nr_accesses = UINT_MAX,
		.min_age_region = 0,
		.max_age_region = UINT_MAX,
	};
	struct damos_quota q_on = { .sz = SZ_4M };
	struct damos_quota q_off = { .sz = SZ_4M, .outcome_disable = true };
	struct damos_watermarks w = {};
	struct damos *s_hot, *s_cold, *s_off, *s_extra[3], *src_hot;
	unsigned int saved_mode = outcome_age_reset_mode;
	int i;

	if (!c || !src || !t || !r) {
		if (r)
			damon_free_region(r);
		if (t)
			damon_free_target(t);
		if (src)
			damon_destroy_ctx(src);
		if (c)
			damon_destroy_ctx(c);
		kunit_skip(test, "alloc fail");
	}
	damon_add_region(r, t);
	damon_add_target(c, t);
	c->attrs.sample_interval = 5000;
	c->passed_sample_intervals = 1000;

	s_hot = damon_new_scheme(&pat, DAMOS_MIGRATE_HOT, 100000, &q_on, &w, 0);
	s_cold = damon_new_scheme(&pat, DAMOS_MIGRATE_COLD, 100000, &q_on, &w, 1);
	s_off = damon_new_scheme(&pat, DAMOS_MIGRATE_COLD, 100000, &q_off, &w, 1);
	KUNIT_ASSERT_NOT_NULL(test, s_hot);
	KUNIT_ASSERT_NOT_NULL(test, s_cold);
	KUNIT_ASSERT_NOT_NULL(test, s_off);
	damon_add_scheme(c, s_hot);
	damon_add_scheme(c, s_cold);
	damon_add_scheme(c, s_off);
	KUNIT_EXPECT_EQ(test, s_hot->outcome_slot, 0);
	KUNIT_EXPECT_EQ(test, s_cold->outcome_slot, 1);
	KUNIT_EXPECT_EQ(test, s_off->outcome_slot, DAMOS_OUTCOME_SLOT_NONE);
	KUNIT_EXPECT_FALSE(test, damos_outcome_owned(c, s_off));

	/* 槽位上限与超出退化为 SLOT_NONE */
	for (i = 0; i < 3; i++) {
		s_extra[i] = damon_new_scheme(&pat, DAMOS_MIGRATE_HOT,
				100000, &q_on, &w, 0);
		KUNIT_ASSERT_NOT_NULL(test, s_extra[i]);
		damon_add_scheme(c, s_extra[i]);
	}
	KUNIT_EXPECT_EQ(test, s_extra[0]->outcome_slot, 2);
	KUNIT_EXPECT_EQ(test, s_extra[1]->outcome_slot, 3);
	KUNIT_EXPECT_EQ(test, s_extra[2]->outcome_slot, DAMOS_OUTCOME_SLOT_NONE);

	/* HOT 与 COLD 各自独立退避、直方图与方向性冷热重置 */
	damos_outcome_update(c, r, s_hot, SZ_1M, 0, 0);
	damos_outcome_update(c, r, s_hot, SZ_1M, 0, 0);
	KUNIT_EXPECT_TRUE(test, damos_outcome_backed_off(c, r, s_hot));
	KUNIT_EXPECT_FALSE(test, damos_outcome_backed_off(c, r, s_cold));
	KUNIT_EXPECT_EQ(test, damos_outcome_hist_sz(c, r, s_hot), 0ul);
	KUNIT_EXPECT_EQ(test, damos_outcome_hist_sz(c, r, s_cold), SZ_1M);

	damos_outcome_update(c, r, s_cold, SZ_1M, 0, 0);
	damos_outcome_update(c, r, s_cold, SZ_1M, 0, 0);
	KUNIT_EXPECT_TRUE(test, damos_outcome_backed_off(c, r, s_cold));
	KUNIT_EXPECT_TRUE(test,
			!!(r->outcome[1].flags & DAMOS_OUTCOME_F_COLD));
	KUNIT_EXPECT_FALSE(test,
			!!(r->outcome[0].flags & DAMOS_OUTCOME_F_COLD));

	outcome_age_reset_mode = 1;
	/* 冷转热：重置 HOT，不重置 COLD */
	r->last_nr_accesses = 0;
	r->nr_accesses = 12;
	r->nr_accesses_bp = 120000;
	r->age = 5;
	damon_merge_regions_of(t, 2, SZ_4M, NULL, true);
	KUNIT_EXPECT_FALSE(test, damos_outcome_backed_off(c, r, s_hot));
	KUNIT_EXPECT_TRUE(test, damos_outcome_backed_off(c, r, s_cold));

	/* 热转冷：重置 COLD，不重置 HOT */
	damos_outcome_update(c, r, s_hot, SZ_1M, 0, 0);
	damos_outcome_update(c, r, s_hot, SZ_1M, 0, 0);
	KUNIT_EXPECT_TRUE(test, damos_outcome_backed_off(c, r, s_hot));
	r->last_nr_accesses = 12;
	r->nr_accesses = 0;
	r->nr_accesses_bp = 0;
	r->age = 5;
	damon_merge_regions_of(t, 2, SZ_4M, NULL, true);
	KUNIT_EXPECT_TRUE(test, damos_outcome_backed_off(c, r, s_hot));
	KUNIT_EXPECT_FALSE(test, damos_outcome_backed_off(c, r, s_cold));

	/* commit 禁用或删除 scheme 时归还并清零槽位 */
	src_hot = damon_new_scheme(&pat, DAMOS_MIGRATE_HOT, 100000, &q_off, &w, 0);
	KUNIT_ASSERT_NOT_NULL(test, src_hot);
	damon_add_scheme(src, src_hot);
	KUNIT_EXPECT_EQ(test, damon_commit_schemes(c, src), 0);
	KUNIT_EXPECT_EQ(test, s_hot->outcome_slot, DAMOS_OUTCOME_SLOT_NONE);
	KUNIT_EXPECT_EQ(test, r->outcome[0].backoff_until, 0ul);
	KUNIT_EXPECT_EQ(test, r->outcome[0].pass_bp, 10000);
	KUNIT_EXPECT_EQ(test, r->outcome[1].nr_obs, 0);
	KUNIT_EXPECT_EQ(test, r->outcome[1].flags, 0);

	outcome_age_reset_mode = saved_mode;
	damon_destroy_ctx(src);
	damon_destroy_ctx(c);
}

static void damon_test_outcome_typed_failure(struct kunit *test)
{
	struct damon_ctx *c = damon_new_ctx();
	struct damon_region *r = damon_new_region(0, SZ_1M);
	struct damos s_filter = {
		.action = DAMOS_MIGRATE_HOT,
		.apply_interval_us = 100000,
		.outcome_slot = 0,
	};
	struct damos s_alloc = {
		.action = DAMOS_MIGRATE_HOT,
		.apply_interval_us = 100000,
		.outcome_slot = 1,
	};
	struct damos s_isolate = {
		.action = DAMOS_MIGRATE_HOT,
		.apply_interval_us = 100000,
		.outcome_slot = 2,
	};
	unsigned int saved_alloc_max = outcome_alloc_max_exp;
	unsigned int saved_max = outcome_max_exp;
	unsigned int saved_thresh = outcome_streak_thresh;
	int i;

	if (!c || !r) {
		if (r)
			damon_free_region(r);
		if (c)
			damon_destroy_ctx(c);
		kunit_skip(test, "alloc fail");
	}
	c->attrs.sample_interval = 5000;
	c->passed_sample_intervals = 1000;
	outcome_streak_thresh = 2;
	outcome_max_exp = 5;
	outcome_alloc_max_exp = 2;

	/* FILTER 升至 max_exp，ALLOC 受限于 alloc_max_exp，ISOLATE 升至 max_exp */
	for (i = 0; i < 10; i++) {
		damos_outcome_update(c, r, &s_filter, SZ_1M, 0, 0);
		s_alloc.last_outcome_fail_class = DAMOS_OUTCOME_FAIL_ALLOC;
		damos_outcome_update(c, r, &s_alloc, SZ_1M, SZ_1M, 0);
		s_isolate.last_outcome_fail_class = DAMOS_OUTCOME_FAIL_NONE;
		damos_outcome_update(c, r, &s_isolate, SZ_1M, SZ_1M, 0);
	}
	KUNIT_EXPECT_EQ(test, r->outcome[0].backoff_exp, 5);
	KUNIT_EXPECT_EQ(test, r->outcome[1].backoff_exp, 2);
	KUNIT_EXPECT_EQ(test, r->outcome[2].backoff_exp, 5);

	/* alloc_max_exp == 0 时 ALLOC 不递增 streak / 不触发退避，FILTER 仍触发 */
	r->outcome[0].zero_streak = 0;
	r->outcome[0].backoff_exp = 0;
	r->outcome[0].backoff_until = 0;
	r->outcome[1].zero_streak = 0;
	r->outcome[1].backoff_exp = 0;
	r->outcome[1].backoff_until = 0;
	outcome_alloc_max_exp = 0;
	for (i = 0; i < 4; i++) {
		damos_outcome_update(c, r, &s_filter, SZ_1M, 0, 0);
		s_alloc.last_outcome_fail_class = DAMOS_OUTCOME_FAIL_ALLOC;
		damos_outcome_update(c, r, &s_alloc, SZ_1M, SZ_1M, 0);
	}
	KUNIT_EXPECT_EQ(test, r->outcome[0].backoff_exp, 3);
	KUNIT_EXPECT_EQ(test, r->outcome[1].zero_streak, 0);
	KUNIT_EXPECT_EQ(test, r->outcome[1].backoff_exp, 0);
	KUNIT_EXPECT_FALSE(test, damos_outcome_backed_off(c, r, &s_alloc));

	outcome_alloc_max_exp = saved_alloc_max;
	outcome_max_exp = saved_max;
	outcome_streak_thresh = saved_thresh;
	damon_free_region(r);
	damon_destroy_ctx(c);
}

static void damon_test_outcome_paddr_actions(struct kunit *test)
{
	struct damon_ctx *c_pa = damon_new_ctx();
	struct damon_ctx *c_va = damon_new_ctx();
	struct damon_ctx *dst = damon_new_ctx();
	struct damon_target *t = damon_new_target();
	struct damon_region *r = damon_new_region(0, SZ_1M);
	struct damos_access_pattern pat = {
		.min_sz_region = 0,
		.max_sz_region = ULONG_MAX,
		.min_nr_accesses = 0,
		.max_nr_accesses = UINT_MAX,
		.min_age_region = 0,
		.max_age_region = UINT_MAX,
	};
	struct damos_quota q_on = { .sz = SZ_4M };
	struct damos_watermarks w = {};
	struct damos *s_po, *s_prio, *s_deprio, *s_stat;
	struct damos *va_po, *va_prio, *va_deprio;
	unsigned int saved_mode = outcome_age_reset_mode;

	if (!c_pa || !c_va || !dst || !t || !r) {
		if (r)
			damon_free_region(r);
		if (t)
			damon_free_target(t);
		if (dst)
			damon_destroy_ctx(dst);
		if (c_va)
			damon_destroy_ctx(c_va);
		if (c_pa)
			damon_destroy_ctx(c_pa);
		kunit_skip(test, "alloc fail");
	}
	damon_add_region(r, t);
	damon_add_target(c_pa, t);
	c_pa->ops.id = DAMON_OPS_PADDR;
	c_pa->attrs.sample_interval = 5000;
	c_pa->passed_sample_intervals = 1000;
	c_va->ops.id = DAMON_OPS_VADDR;

	s_po = damon_new_scheme(&pat, DAMOS_PAGEOUT, 100000, &q_on, &w,
			NUMA_NO_NODE);
	s_prio = damon_new_scheme(&pat, DAMOS_LRU_PRIO, 100000, &q_on, &w,
			NUMA_NO_NODE);
	s_deprio = damon_new_scheme(&pat, DAMOS_LRU_DEPRIO, 100000, &q_on, &w,
			NUMA_NO_NODE);
	s_stat = damon_new_scheme(&pat, DAMOS_STAT, 100000, &q_on, &w,
			NUMA_NO_NODE);
	KUNIT_ASSERT_NOT_NULL(test, s_po);
	KUNIT_ASSERT_NOT_NULL(test, s_prio);
	KUNIT_ASSERT_NOT_NULL(test, s_deprio);
	KUNIT_ASSERT_NOT_NULL(test, s_stat);
	damon_add_scheme(c_pa, s_po);
	damon_add_scheme(c_pa, s_prio);
	damon_add_scheme(c_pa, s_deprio);
	damon_add_scheme(c_pa, s_stat);

	/* PADDR 下 PAGEOUT/LRU_PRIO/LRU_DEPRIO 各获独立槽位，STAT 不占位 */
	KUNIT_EXPECT_EQ(test, s_po->outcome_slot, 0);
	KUNIT_EXPECT_EQ(test, s_prio->outcome_slot, 1);
	KUNIT_EXPECT_EQ(test, s_deprio->outcome_slot, 2);
	KUNIT_EXPECT_EQ(test, s_stat->outcome_slot, DAMOS_OUTCOME_SLOT_NONE);
	KUNIT_EXPECT_TRUE(test, damos_outcome_owned(c_pa, s_po));
	KUNIT_EXPECT_TRUE(test, damos_outcome_owned(c_pa, s_prio));
	KUNIT_EXPECT_TRUE(test, damos_outcome_owned(c_pa, s_deprio));
	KUNIT_EXPECT_FALSE(test, damos_outcome_owned(c_pa, s_stat));

	/* VADDR 下仅迁移动作合格，PAGEOUT 与 LRU 均保持 SLOT_NONE */
	va_po = damon_new_scheme(&pat, DAMOS_PAGEOUT, 100000, &q_on, &w,
			NUMA_NO_NODE);
	va_prio = damon_new_scheme(&pat, DAMOS_LRU_PRIO, 100000, &q_on, &w,
			NUMA_NO_NODE);
	va_deprio = damon_new_scheme(&pat, DAMOS_LRU_DEPRIO, 100000, &q_on, &w,
			NUMA_NO_NODE);
	KUNIT_ASSERT_NOT_NULL(test, va_po);
	KUNIT_ASSERT_NOT_NULL(test, va_prio);
	KUNIT_ASSERT_NOT_NULL(test, va_deprio);
	damon_add_scheme(c_va, va_po);
	damon_add_scheme(c_va, va_prio);
	damon_add_scheme(c_va, va_deprio);
	KUNIT_EXPECT_EQ(test, va_po->outcome_slot, DAMOS_OUTCOME_SLOT_NONE);
	KUNIT_EXPECT_EQ(test, va_prio->outcome_slot, DAMOS_OUTCOME_SLOT_NONE);
	KUNIT_EXPECT_EQ(test, va_deprio->outcome_slot, DAMOS_OUTCOME_SLOT_NONE);
	KUNIT_EXPECT_FALSE(test, damos_outcome_owned(c_va, va_po));

	/* PAGEOUT / LRU_DEPRIO 置 COLD 标记（热转冷重置），LRU_PRIO 置热端（冷转热重置） */
	damos_outcome_update(c_pa, r, s_po, SZ_1M, 0, 0);
	damos_outcome_update(c_pa, r, s_po, SZ_1M, 0, 0);
	damos_outcome_update(c_pa, r, s_prio, SZ_1M, 0, 0);
	damos_outcome_update(c_pa, r, s_prio, SZ_1M, 0, 0);
	damos_outcome_update(c_pa, r, s_deprio, SZ_1M, 0, 0);
	damos_outcome_update(c_pa, r, s_deprio, SZ_1M, 0, 0);
	KUNIT_EXPECT_TRUE(test, !!(r->outcome[0].flags & DAMOS_OUTCOME_F_COLD));
	KUNIT_EXPECT_FALSE(test, !!(r->outcome[1].flags & DAMOS_OUTCOME_F_COLD));
	KUNIT_EXPECT_TRUE(test, !!(r->outcome[2].flags & DAMOS_OUTCOME_F_COLD));
	KUNIT_EXPECT_TRUE(test, damos_outcome_backed_off(c_pa, r, s_po));
	KUNIT_EXPECT_TRUE(test, damos_outcome_backed_off(c_pa, r, s_prio));
	KUNIT_EXPECT_TRUE(test, damos_outcome_backed_off(c_pa, r, s_deprio));

	outcome_age_reset_mode = 1;
	r->last_nr_accesses = 0;
	r->nr_accesses = 10;
	r->nr_accesses_bp = 100000;
	r->age = 3;
	damon_merge_regions_of(t, 2, SZ_4M, NULL, true);
	KUNIT_EXPECT_FALSE(test, damos_outcome_backed_off(c_pa, r, s_prio));
	KUNIT_EXPECT_TRUE(test, damos_outcome_backed_off(c_pa, r, s_po));
	KUNIT_EXPECT_TRUE(test, damos_outcome_backed_off(c_pa, r, s_deprio));

	r->last_nr_accesses = 10;
	r->nr_accesses = 0;
	r->nr_accesses_bp = 0;
	r->age = 3;
	damon_merge_regions_of(t, 2, SZ_4M, NULL, true);
	KUNIT_EXPECT_FALSE(test, damos_outcome_backed_off(c_pa, r, s_po));
	KUNIT_EXPECT_FALSE(test, damos_outcome_backed_off(c_pa, r, s_deprio));

	/* 整 ctx 提交把 PADDR + PAGEOUT 同步给新建 VADDR dst 时也应分配槽位 */
	KUNIT_EXPECT_EQ(test, dst->ops.id, DAMON_OPS_VADDR);
	KUNIT_EXPECT_EQ(test, damon_commit_ctx(dst, c_pa), 0);
	KUNIT_EXPECT_EQ(test, dst->ops.id, DAMON_OPS_PADDR);
	KUNIT_EXPECT_EQ(test, damon_nth_scheme(0, dst)->outcome_slot, 0);
	KUNIT_EXPECT_EQ(test, damon_nth_scheme(1, dst)->outcome_slot, 1);
	KUNIT_EXPECT_EQ(test, damon_nth_scheme(2, dst)->outcome_slot, 2);
	KUNIT_EXPECT_EQ(test, damon_nth_scheme(3, dst)->outcome_slot,
			DAMOS_OUTCOME_SLOT_NONE);

	/* 2-pass 槽分配与策略变更历史重置验证 */
	{
		struct damon_ctx *src2 = damon_new_ctx();
		struct damon_ctx *dst2 = damon_new_ctx();
		struct damon_target *t2 = damon_new_target();
		struct damon_region *r2 = damon_new_region(0, SZ_1M);
		struct damos_quota q_off = { .sz = SZ_4M, .outcome_disable = true };
		struct damos_filter *f0, *f1;
		unsigned int dst_nodes[] = { 1 };
		unsigned int dst_weights[] = { 100 };
		struct damos *d_s0, *d_s1, *d_s2, *d_s3, *d_s4;
		struct damos *u_s0, *u_s1, *u_s2, *u_s3, *u_s4;

		KUNIT_ASSERT_NOT_NULL(test, src2);
		KUNIT_ASSERT_NOT_NULL(test, dst2);
		KUNIT_ASSERT_NOT_NULL(test, t2);
		KUNIT_ASSERT_NOT_NULL(test, r2);
		damon_add_region(r2, t2);
		damon_add_target(dst2, t2);
		dst2->ops.id = DAMON_OPS_PADDR;
		src2->ops.id = DAMON_OPS_PADDR;

		/* scheme 0 初始禁用，scheme 1..4 占满全部 4 个槽位 */
		d_s0 = damon_new_scheme(&pat, DAMOS_PAGEOUT, 100000, &q_off, &w,
				NUMA_NO_NODE);
		d_s1 = damon_new_scheme(&pat, DAMOS_MIGRATE_HOT, 100000, &q_on, &w, 0);
		d_s2 = damon_new_scheme(&pat, DAMOS_MIGRATE_COLD, 100000, &q_on, &w, 1);
		d_s3 = damon_new_scheme(&pat, DAMOS_LRU_PRIO, 100000, &q_on, &w,
				NUMA_NO_NODE);
		d_s4 = damon_new_scheme(&pat, DAMOS_LRU_DEPRIO, 100000, &q_on, &w,
				NUMA_NO_NODE);
		KUNIT_ASSERT_NOT_NULL(test, d_s0);
		KUNIT_ASSERT_NOT_NULL(test, d_s1);
		KUNIT_ASSERT_NOT_NULL(test, d_s2);
		KUNIT_ASSERT_NOT_NULL(test, d_s3);
		KUNIT_ASSERT_NOT_NULL(test, d_s4);
		damon_add_scheme(dst2, d_s0);
		damon_add_scheme(dst2, d_s1);
		damon_add_scheme(dst2, d_s2);
		damon_add_scheme(dst2, d_s3);
		damon_add_scheme(dst2, d_s4);
		KUNIT_EXPECT_EQ(test, d_s0->outcome_slot, DAMOS_OUTCOME_SLOT_NONE);
		KUNIT_EXPECT_EQ(test, d_s4->outcome_slot, 3);

		f0 = damos_new_filter(DAMOS_FILTER_TYPE_ANON, true, true);
		KUNIT_ASSERT_NOT_NULL(test, f0);
		damos_add_filter(d_s1, f0);
		damos_outcome_update(dst2, r2, d_s1, SZ_1M, SZ_1M, SZ_1M);
		damos_outcome_update(dst2, r2, d_s2, SZ_1M, SZ_1M, SZ_1M);
		damos_outcome_update(dst2, r2, d_s3, SZ_1M, SZ_1M, SZ_1M);
		KUNIT_EXPECT_EQ(test, r2->outcome[d_s1->outcome_slot].nr_obs, 1);
		KUNIT_EXPECT_EQ(test, r2->outcome[d_s2->outcome_slot].nr_obs, 1);
		KUNIT_EXPECT_EQ(test, r2->outcome[d_s3->outcome_slot].nr_obs, 1);

		/* 同轮 commit：启用 s0、改 s1 ops_filter、改 s2 dests、仅改 s3 quota、禁用 s4 */
		u_s0 = damon_new_scheme(&pat, DAMOS_PAGEOUT, 100000, &q_on, &w,
				NUMA_NO_NODE);
		u_s1 = damon_new_scheme(&pat, DAMOS_MIGRATE_HOT, 100000, &q_on, &w, 0);
		u_s2 = damon_new_scheme(&pat, DAMOS_MIGRATE_COLD, 100000, &q_on, &w, 1);
		u_s3 = damon_new_scheme(&pat, DAMOS_LRU_PRIO, 100000,
				&(struct damos_quota){ .sz = SZ_8M }, &w,
				NUMA_NO_NODE);
		u_s4 = damon_new_scheme(&pat, DAMOS_LRU_DEPRIO, 100000, &q_off, &w,
				NUMA_NO_NODE);
		KUNIT_ASSERT_NOT_NULL(test, u_s0);
		KUNIT_ASSERT_NOT_NULL(test, u_s1);
		KUNIT_ASSERT_NOT_NULL(test, u_s2);
		KUNIT_ASSERT_NOT_NULL(test, u_s3);
		KUNIT_ASSERT_NOT_NULL(test, u_s4);

		f1 = damos_new_filter(DAMOS_FILTER_TYPE_MEMCG, true, false);
		KUNIT_ASSERT_NOT_NULL(test, f1);
		f1->memcg_id = 42;
		damos_add_filter(u_s1, f1);
		KUNIT_ASSERT_EQ(test,
				damos_test_help_dests_setup(&u_s2->migrate_dests,
					dst_nodes, dst_weights, 1), 0);
		damon_add_scheme(src2, u_s0);
		damon_add_scheme(src2, u_s1);
		damon_add_scheme(src2, u_s2);
		damon_add_scheme(src2, u_s3);
		damon_add_scheme(src2, u_s4);

		KUNIT_EXPECT_EQ(test, damon_commit_ctx(dst2, src2), 0);
		/* s4 释放的 slot 3 必须在同一次 commit 中立刻复用给 s0 */
		KUNIT_EXPECT_EQ(test, d_s4->outcome_slot, DAMOS_OUTCOME_SLOT_NONE);
		KUNIT_EXPECT_EQ(test, d_s0->outcome_slot, 3);
		/* 过滤器和迁移目标变更重置历史，仅改 quota 保留历史 */
		KUNIT_EXPECT_EQ(test, r2->outcome[d_s1->outcome_slot].nr_obs, 0);
		KUNIT_EXPECT_EQ(test, r2->outcome[d_s2->outcome_slot].nr_obs, 0);
		KUNIT_EXPECT_EQ(test, r2->outcome[d_s3->outcome_slot].nr_obs, 1);

		damon_destroy_ctx(src2);
		damon_destroy_ctx(dst2);
	}

	outcome_age_reset_mode = saved_mode;
	damon_destroy_ctx(dst);
	damon_destroy_ctx(c_va);
	damon_destroy_ctx(c_pa);
}

static void damon_test_outcome_spatial_refinement(struct kunit *test)
{
	struct damon_ctx *c = damon_new_ctx();
	struct damon_target *t = damon_new_target();
	struct damon_region *r0, *r1, *r2, *r3;
	struct damos s = {
		.action = DAMOS_MIGRATE_HOT,
		.apply_interval_us = 100000,
		.outcome_slot = 0,
	};
	unsigned int saved_spatial = outcome_spatial_mode;
	unsigned int saved_diff = outcome_merge_diff_bp;
	unsigned long saved_split_min = outcome_split_min_sz;
	unsigned int saved_split_max = outcome_split_max_per_aggr;
	unsigned int saved_thresh = outcome_streak_thresh;
	int i;

	if (!c || !t) {
		if (t)
			damon_free_target(t);
		if (c)
			damon_destroy_ctx(c);
		kunit_skip(test, "alloc fail");
	}
	damon_add_target(c, t);
	c->attrs.sample_interval = 5000;
	c->attrs.aggr_interval = 100000;
	c->attrs.max_nr_regions = 6;
	c->passed_sample_intervals = 1000;
	outcome_spatial_mode = 2;
	outcome_merge_diff_bp = 2500;
	outcome_split_min_sz = SZ_256K;
	outcome_split_max_per_aggr = 16;
	outcome_streak_thresh = 2;

	r0 = damon_new_region(0, SZ_2M);
	r1 = damon_new_region(SZ_2M, SZ_4M);
	r2 = damon_new_region(SZ_4M, SZ_4M + SZ_2M);
	r3 = damon_new_region(SZ_4M + SZ_2M, SZ_8M);
	if (!r0 || !r1 || !r2 || !r3) {
		if (r0)
			damon_free_region(r0);
		if (r1)
			damon_free_region(r1);
		if (r2)
			damon_free_region(r2);
		if (r3)
			damon_free_region(r3);
		damon_destroy_ctx(c);
		kunit_skip(test, "region alloc fail");
	}
	damon_add_region(r0, t);
	damon_add_region(r1, t);
	damon_add_region(r2, t);
	damon_add_region(r3, t);

	/* 1. F_MIXED 置位/清除与 ALLOC / ISOLATE 免疫及 pass_bp 衰减 */
	damos_outcome_update(c, r0, &s, SZ_2M, SZ_1M, SZ_1M);
	KUNIT_EXPECT_TRUE(test, !!(r0->outcome[0].flags & DAMOS_OUTCOME_F_MIXED));
	damos_outcome_update(c, r0, &s, SZ_2M, SZ_2M, SZ_2M);
	KUNIT_EXPECT_FALSE(test, !!(r0->outcome[0].flags & DAMOS_OUTCOME_F_MIXED));
	s.last_outcome_fail_class = DAMOS_OUTCOME_FAIL_ALLOC;
	damos_outcome_update(c, r0, &s, SZ_2M, SZ_2M, 0);
	KUNIT_EXPECT_FALSE(test, !!(r0->outcome[0].flags & DAMOS_OUTCOME_F_MIXED));
	s.last_outcome_fail_class = DAMOS_OUTCOME_FAIL_NONE;
	memset(&r0->outcome[0], 0, sizeof(r0->outcome[0]));
	damos_outcome_update(c, r0, &s, SZ_2M, SZ_1M, 0);
	KUNIT_EXPECT_EQ(test, r0->outcome[0].pass_bp, 0);
	KUNIT_EXPECT_FALSE(test, !!(r0->outcome[0].flags & DAMOS_OUTCOME_F_MIXED));
	memset(&r0->outcome[0], 0, sizeof(r0->outcome[0]));
	/* 边缘极低(5%)或近纯目标(95%)噪点不得触发 F_MIXED 过分裂 */
	damos_outcome_update(c, r0, &s, SZ_2M, 100 * SZ_1K, 100 * SZ_1K);
	KUNIT_EXPECT_FALSE(test, !!(r0->outcome[0].flags & DAMOS_OUTCOME_F_MIXED));
	memset(&r0->outcome[0], 0, sizeof(r0->outcome[0]));
	damos_outcome_update(c, r0, &s, SZ_2M, SZ_2M - 100 * SZ_1K,
			SZ_2M - 100 * SZ_1K);
	KUNIT_EXPECT_FALSE(test, !!(r0->outcome[0].flags & DAMOS_OUTCOME_F_MIXED));
	memset(&r0->outcome[0], 0, sizeof(r0->outcome[0]));

	/* 2. M3a 合并隔离：r0 纯目标(10000)、r1 混合(5000, MIXED)、r2/r3 纯诱饵退避(0) */
	damos_outcome_update(c, r0, &s, SZ_2M, SZ_2M, SZ_2M);
	damos_outcome_update(c, r1, &s, SZ_2M, SZ_1M, SZ_1M);
	for (i = 0; i < 2; i++) {
		damos_outcome_update(c, r2, &s, SZ_2M, 0, 0);
		damos_outcome_update(c, r3, &s, SZ_2M, 0, 0);
	}
	KUNIT_EXPECT_FALSE(test, damon_outcome_merge_compatible(c, r0, r1));
	KUNIT_EXPECT_FALSE(test, damon_outcome_merge_compatible(c, r1, r2));
	KUNIT_EXPECT_TRUE(test, damon_outcome_merge_compatible(c, r2, r3));

	/* 同质诱饵 r2/r3 合并，异质边界 r0/r1 与 r1/r2 保留 */
	kdamond_merge_regions(c, 2, SZ_16M);
	KUNIT_EXPECT_EQ(test, damon_nr_regions(t), 3u);
	KUNIT_EXPECT_EQ(test, damon_sz_region(r2), SZ_4M);

	/* 超过 max_nr_regions 时后续循环关闭 outcome 隔离以保证收敛 */
	c->attrs.max_nr_regions = 1;
	kdamond_merge_regions(c, 2, SZ_16M);
	KUNIT_EXPECT_EQ(test, damon_nr_regions(t), 1u);

	/* 重建 r0(纯目标)/r1(2M MIXED)/r2(4M MIXED) 测试 M3b 定向二分与上限约束 */
	damon_destroy_region(r0, t);
	r0 = damon_new_region(0, SZ_2M);
	r1 = damon_new_region(SZ_2M, SZ_4M);
	r2 = damon_new_region(SZ_4M, SZ_4M + SZ_256K);
	KUNIT_ASSERT_NOT_NULL(test, r0);
	KUNIT_ASSERT_NOT_NULL(test, r1);
	KUNIT_ASSERT_NOT_NULL(test, r2);
	damon_add_region(r0, t);
	damon_add_region(r1, t);
	damon_add_region(r2, t);
	damos_outcome_update(c, r0, &s, SZ_2M, SZ_2M, SZ_2M);
	damos_outcome_update(c, r1, &s, SZ_2M, SZ_1M, SZ_1M);
	damos_outcome_update(c, r2, &s, SZ_256K, SZ_128K, SZ_128K);

	/* 当前 nr_regions=3，设 max_nr_regions=4 (> max/2，常规 split 不触发，但 M3b 应二分 r1 而不越过 min_split 或 max_nr_regions) */
	c->attrs.max_nr_regions = 4;
	kdamond_split_regions(c);
	KUNIT_EXPECT_EQ(test, damon_nr_regions(t), 4u);
	KUNIT_EXPECT_EQ(test, damon_sz_region(r1), SZ_1M);
	KUNIT_EXPECT_FALSE(test, !!(r1->outcome[0].flags & DAMOS_OUTCOME_F_MIXED));
	{
		struct damon_region *r1_right = damon_next_region(r1);
		struct damos_outcome_state saved_r2 = r2->outcome[0];

		KUNIT_EXPECT_FALSE(test, !!(r1_right->outcome[0].flags &
					DAMOS_OUTCOME_F_MIXED));
		KUNIT_EXPECT_TRUE(test, !!(r1->outcome[0].flags &
					DAMOS_OUTCOME_F_SPLIT_HOLD));
		KUNIT_EXPECT_TRUE(test, !!(r1_right->outcome[0].flags &
					DAMOS_OUTCOME_F_SPLIT_HOLD));
		KUNIT_EXPECT_FALSE(test, damon_outcome_merge_compatible(c,
					r1, r1_right));

		/* 分裂子区间也不应与未观测邻区（nr_obs == 0）直接合并 */
		memset(&r2->outcome[0], 0, sizeof(r2->outcome[0]));
		KUNIT_EXPECT_FALSE(test, damon_outcome_merge_compatible(c,
					r1_right, r2));
		r2->outcome[0] = saved_r2;

		/* r2=256K < 2 * 256K，即使再次分裂也不应拆碎至 min_split 以下 */
		c->attrs.max_nr_regions = 8;
		kdamond_outcome_split_mixed(c);
		KUNIT_EXPECT_EQ(test, damon_sz_region(r2), SZ_256K);

		/* 模拟 apply==aggr 下轮先 merge 再 apply：SPLIT_HOLD 必须阻止提前撤销分裂 */
		kdamond_merge_regions(c, 2, SZ_16M);
		KUNIT_EXPECT_EQ(test, damon_nr_regions(t), 4u);
		KUNIT_EXPECT_EQ(test, damon_sz_region(r1), SZ_1M);
		KUNIT_EXPECT_EQ(test, damon_sz_region(r1_right), SZ_1M);

		/* 两侧均获得独立 apply 观测后清除 SPLIT_HOLD；纯左并回 r0，纯右由 M3a 隔离 */
		damos_outcome_update(c, r1, &s, SZ_1M, SZ_1M, SZ_1M);
		damos_outcome_update(c, r1_right, &s, SZ_1M, 0, 0);
		KUNIT_EXPECT_FALSE(test, !!(r1->outcome[0].flags &
					DAMOS_OUTCOME_F_SPLIT_HOLD));
		KUNIT_EXPECT_FALSE(test, !!(r1_right->outcome[0].flags &
					DAMOS_OUTCOME_F_SPLIT_HOLD));
		kdamond_merge_regions(c, 2, SZ_16M);
		KUNIT_EXPECT_EQ(test, damon_nr_regions(t), 3u);
		KUNIT_EXPECT_EQ(test, damon_sz_region(r0), SZ_3M);

		/* spatial_mode=0 回退兼容性（即使 SPLIT_HOLD 存在亦退回兼容） */
		outcome_spatial_mode = 0;
		KUNIT_EXPECT_TRUE(test, damon_outcome_merge_compatible(c,
					r0, r1_right));
		outcome_spatial_mode = 2;

		/* age=0 变化同样释放 SPLIT_HOLD */
		r1_right->outcome[0].flags |= DAMOS_OUTCOME_F_SPLIT_HOLD;
		r1_right->last_nr_accesses = 0;
		r1_right->nr_accesses = 10;
		kdamond_merge_regions(c, 2, SZ_16M);
		KUNIT_EXPECT_FALSE(test, !!(r1_right->outcome[0].flags &
					DAMOS_OUTCOME_F_SPLIT_HOLD));

		/* max_nr_regions 超限时关闭 outcome 隔离以保证收敛，同时清理合并残余 SPLIT_HOLD */
		r0->outcome[0].flags |= DAMOS_OUTCOME_F_SPLIT_HOLD;
		c->attrs.max_nr_regions = 1;
		kdamond_merge_regions(c, 2, SZ_16M);
		KUNIT_EXPECT_EQ(test, damon_nr_regions(t), 1u);
		KUNIT_EXPECT_FALSE(test, !!(damon_first_region(t)->outcome[0].flags &
					DAMOS_OUTCOME_F_SPLIT_HOLD));
	}

	/* 纯大区与小 MIXED 条带合并不得传染 F_MIXED；未观测区合并须清除 F_MIXED */
	{
		struct damon_region *lp = damon_new_region(0, 32 * SZ_1M);
		struct damon_region *sm = damon_new_region(32 * SZ_1M,
				32 * SZ_1M + SZ_256K);
		u16 tmp_bp = 0;

		KUNIT_ASSERT_NOT_NULL(test, lp);
		KUNIT_ASSERT_NOT_NULL(test, sm);
		lp->outcome[0].nr_obs = 1;
		lp->outcome[0].pass_bp = 10000;
		lp->outcome[0].flags = 0;
		sm->outcome[0].nr_obs = 1;
		sm->outcome[0].pass_bp = 5000;
		sm->outcome[0].flags = DAMOS_OUTCOME_F_MIXED;
		damon_merge_outcome_state(lp, sm);
		KUNIT_EXPECT_GT(test, (unsigned int)lp->outcome[0].pass_bp,
				8500u);
		KUNIT_EXPECT_FALSE(test, !!(lp->outcome[0].flags &
					DAMOS_OUTCOME_F_MIXED));
		KUNIT_EXPECT_EQ(test, damon_outcome_mixed_slot(lp, &tmp_bp),
				-1);

		/* 未观测区(nr_obs=0)合并 MIXED 区同样清除 F_MIXED */
		lp->outcome[0].nr_obs = 0;
		lp->outcome[0].pass_bp = 10000;
		lp->outcome[0].flags = 0;
		sm->outcome[0].nr_obs = 1;
		sm->outcome[0].pass_bp = 5000;
		sm->outcome[0].flags = DAMOS_OUTCOME_F_MIXED;
		damon_merge_outcome_state(lp, sm);
		KUNIT_EXPECT_EQ(test, lp->outcome[0].nr_obs, 0);
		KUNIT_EXPECT_FALSE(test, !!(lp->outcome[0].flags &
					DAMOS_OUTCOME_F_MIXED));
		KUNIT_EXPECT_EQ(test, damon_outcome_mixed_slot(lp, &tmp_bp),
				-1);
		damon_free_region(lp);
		damon_free_region(sm);
	}

	outcome_spatial_mode = saved_spatial;
	outcome_merge_diff_bp = saved_diff;
	outcome_split_min_sz = saved_split_min;
	outcome_split_max_per_aggr = saved_split_max;
	outcome_streak_thresh = saved_thresh;
	damon_destroy_ctx(c);
}

/* 固定参数并自动清理，避免断言失败影响后续测试。 */
struct damon_test_qsplit {
	struct damon_ctx *c;
	struct damon_target *t;
	struct damon_region *r;
	struct damos *s;
	unsigned int stride, low_bp, floor_bp, streak_thresh, max_exp;
	unsigned int spatial_mode;
};

static void damon_test_qsplit_cleanup(void *data)
{
	struct damon_test_qsplit *f = data;

	outcome_qsplit_stride_slices = f->stride;
	outcome_low_bp = f->low_bp;
	outcome_floor_bp = f->floor_bp;
	outcome_streak_thresh = f->streak_thresh;
	outcome_max_exp = f->max_exp;
	outcome_spatial_mode = f->spatial_mode;
	damon_destroy_ctx(f->c);
}

static unsigned long damon_test_qsplit_apply(struct damon_ctx *c,
		struct damon_target *t, struct damon_region *r,
		struct damos *s, unsigned long *passed)
{
	*passed = 0;
	return 0;
}

static void damon_test_qsplit_init(struct kunit *test,
		struct damon_test_qsplit *f, enum damos_action action)
{
	struct damos_access_pattern pat = {
		.max_sz_region = ULONG_MAX,
		.max_nr_accesses = UINT_MAX,
		.max_age_region = UINT_MAX,
	};
	struct damos_quota q = { .fail_charge_denom = 1 };
	struct damos_watermarks w = {};

	f->stride = outcome_qsplit_stride_slices;
	f->low_bp = outcome_low_bp;
	f->floor_bp = outcome_floor_bp;
	f->streak_thresh = outcome_streak_thresh;
	f->max_exp = outcome_max_exp;
	f->spatial_mode = outcome_spatial_mode;
	f->c = damon_new_ctx();
	KUNIT_ASSERT_NOT_NULL(test, f->c);
	KUNIT_ASSERT_EQ(test, kunit_add_action_or_reset(test,
			damon_test_qsplit_cleanup, f), 0);
	outcome_qsplit_stride_slices = 4;
	outcome_low_bp = 100;
	outcome_floor_bp = 100;
	outcome_streak_thresh = 2;
	outcome_max_exp = 5;
	f->c->attrs.sample_interval = 5000;
	f->c->passed_sample_intervals = 1000;
	f->c->ops.apply_scheme = damon_test_qsplit_apply;
	f->c->ops.id = DAMON_OPS_PADDR;
	f->t = damon_new_target();
	KUNIT_ASSERT_NOT_NULL(test, f->t);
	damon_add_target(f->c, f->t);
	f->r = damon_new_region(0, SZ_8M);
	KUNIT_ASSERT_NOT_NULL(test, f->r);
	damon_add_region(f->r, f->t);
	f->s = damon_new_scheme(&pat, action, 100000,
			&q, &w, 0);
	KUNIT_ASSERT_NOT_NULL(test, f->s);
	damon_add_scheme(f->c, f->s);
	KUNIT_ASSERT_EQ(test, f->s->outcome_slot, (u8)0);
	f->s->quota.esz = SZ_1M;
}

static void damon_test_outcome_qsplit_stride(struct kunit *test)
{
	struct damon_test_qsplit *f;
	struct damon_region *r, *tail;
	int i;

	f = kunit_kzalloc(test, sizeof(*f), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, f);
	damon_test_qsplit_init(test, f, DAMOS_MIGRATE_HOT);
	r = f->r;
	for (i = 1; i <= 4; i++) {
		damos_apply_scheme(f->c, f->t, r, f->s);
		KUNIT_ASSERT_EQ(test, damon_nr_regions(f->t), (unsigned int)i + 1);
		tail = damon_next_region(r);
		KUNIT_EXPECT_EQ(test, tail->ar.start, (unsigned long)i * SZ_1M);
		KUNIT_EXPECT_EQ(test, tail->ar.end, (unsigned long)SZ_8M);
		KUNIT_EXPECT_EQ(test, tail->outcome[0].pass_bp,
				r->outcome[0].pass_bp);
		KUNIT_EXPECT_EQ(test, tail->outcome[0].pass_bp, (u16)0);
		KUNIT_EXPECT_GE(test, tail->outcome[0].nr_obs, (u8)1);
		if (i < 4) {
			KUNIT_EXPECT_PTR_EQ(test, f->s->outcome_qsplit_tail, tail);
			KUNIT_EXPECT_EQ(test, f->s->outcome_qsplit_run, (unsigned int)i);
			KUNIT_EXPECT_FALSE(test, !!(tail->outcome[0].flags &
					DAMOS_OUTCOME_F_TAIL_DEFER));
			KUNIT_EXPECT_FALSE(test, damos_outcome_backed_off(f->c,
					tail, f->s));
			if (IS_ENABLED(CONFIG_DAMON_OUTCOME_YIELD_HISTOGRAM))
				KUNIT_EXPECT_EQ(test, damos_outcome_hist_sz(f->c,
						tail, f->s), max(ALIGN(
						damon_sz_region(tail) / 100,
						f->c->min_region_sz),
						f->c->min_region_sz));
		} else {
			KUNIT_EXPECT_PTR_EQ(test, f->s->outcome_qsplit_tail, NULL);
			KUNIT_EXPECT_EQ(test, f->s->outcome_qsplit_run, 0U);
			KUNIT_EXPECT_TRUE(test, !!(tail->outcome[0].flags &
					DAMOS_OUTCOME_F_TAIL_DEFER));
			KUNIT_EXPECT_EQ(test, tail->outcome[0].backoff_until, 1020UL);
			KUNIT_EXPECT_TRUE(test, damos_outcome_backed_off(f->c,
					tail, f->s));
			f->c->passed_sample_intervals = 1020;
			KUNIT_EXPECT_FALSE(test, damos_outcome_backed_off(f->c,
					tail, f->s));
		}
		r = tail;
	}
}

static void damon_test_outcome_qsplit_reprobe(struct kunit *test)
{
	struct damon_test_qsplit *f;
	struct damos_outcome_state *head, *tail;

	f = kunit_kzalloc(test, sizeof(*f), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, f);
	damon_test_qsplit_init(test, f, DAMOS_MIGRATE_HOT);
	head = &f->r->outcome[0];
	head->pass_bp = 4000;
	head->nr_obs = 3;
	head->zero_streak = 3;
	head->backoff_exp = 2;
	head->backoff_until = f->c->passed_sample_intervals;
	head->flags = DAMOS_OUTCOME_F_TAIL_DEFER;
	f->s->outcome_qsplit_tail = f->r;
	f->s->outcome_qsplit_run = 2;
	KUNIT_EXPECT_FALSE(test, damos_outcome_backed_off(f->c, f->r, f->s));
	damos_apply_scheme(f->c, f->t, f->r, f->s);
	KUNIT_ASSERT_EQ(test, damon_nr_regions(f->t), 2U);
	tail = &damon_next_region(f->r)->outcome[0];
	KUNIT_EXPECT_EQ(test, head->backoff_exp, (u8)3);
	KUNIT_EXPECT_EQ(test, head->backoff_until, 1160UL);
	KUNIT_EXPECT_EQ(test, tail->pass_bp, (u16)2000);
	KUNIT_EXPECT_EQ(test, tail->nr_obs, (u8)4);
	KUNIT_EXPECT_EQ(test, tail->zero_streak, head->zero_streak);
	KUNIT_EXPECT_EQ(test, tail->backoff_exp, head->backoff_exp);
	KUNIT_EXPECT_EQ(test, tail->backoff_until, head->backoff_until);
	KUNIT_EXPECT_EQ(test, tail->flags, head->flags);
	KUNIT_EXPECT_FALSE(test, !!(tail->flags & DAMOS_OUTCOME_F_TAIL_DEFER));
	KUNIT_EXPECT_PTR_EQ(test, f->s->outcome_qsplit_tail, NULL);
	KUNIT_EXPECT_EQ(test, f->s->outcome_qsplit_run, 0U);

	/* 单独验证复制路径清除尾标志，而非依赖 apply 入口清除。 */
	head->flags = DAMOS_OUTCOME_F_COLD | DAMOS_OUTCOME_F_TAIL_DEFER;
	damos_outcome_propagate_split(f->c, f->r, damon_next_region(f->r),
			f->s, true, SZ_1M, 0);
	KUNIT_EXPECT_EQ(test, tail->flags, (u8)DAMOS_OUTCOME_F_COLD);
	KUNIT_EXPECT_EQ(test, head->flags,
			(u8)(DAMOS_OUTCOME_F_COLD | DAMOS_OUTCOME_F_TAIL_DEFER));
}

static void damon_test_outcome_qsplit_merge(struct kunit *test)
{
	struct damon_test_qsplit *f;
	struct damon_region *tail;

	f = kunit_kzalloc(test, sizeof(*f), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, f);
	damon_test_qsplit_init(test, f, DAMOS_MIGRATE_HOT);
	KUNIT_ASSERT_EQ(test, damon_split_region_at(f->t, f->r, SZ_4M), 0);
	tail = damon_next_region(f->r);
	KUNIT_EXPECT_TRUE(test, damos_outcome_merge_ok(f->c, f->r, tail));
	/* 非当前 scheme 的槽位也必须受保护。 */
	tail->outcome[1].flags = DAMOS_OUTCOME_F_TAIL_DEFER;
	KUNIT_EXPECT_FALSE(test, damos_outcome_merge_ok(f->c, f->r, tail));
	tail->outcome[1].flags = 0;
	tail->outcome[1].backoff_until = 1020;
	KUNIT_EXPECT_FALSE(test, damos_outcome_merge_ok(f->c, f->r, tail));
	f->r->outcome[1].backoff_until = 1020;
	KUNIT_EXPECT_TRUE(test, damos_outcome_merge_ok(f->c, f->r, tail));
	f->r->outcome[1].backoff_until = 0;
	tail->outcome[1].flags = DAMOS_OUTCOME_F_TAIL_DEFER;
	/* 隔离 apply 快合并路径，不触发新的 scheme 动作。 */
	f->s->next_apply_sis = 1020;
	f->c->attrs.max_nr_regions = 3;
	damos_apply_target(f->c, f->t, SZ_8M);
	KUNIT_ASSERT_EQ(test, damon_nr_regions(f->t), 2U);
	f->c->attrs.max_nr_regions = 2;
	damos_apply_target(f->c, f->t, SZ_8M);
	KUNIT_EXPECT_EQ(test, damon_nr_regions(f->t), 1U);
	KUNIT_EXPECT_EQ(test, f->r->ar.end, (unsigned long)SZ_8M);
	KUNIT_EXPECT_FALSE(test, !!(f->r->outcome[1].flags &
			DAMOS_OUTCOME_F_TAIL_DEFER));
}

static void damon_test_outcome_qsplit_round_reset(struct kunit *test)
{
	struct damon_test_qsplit *f;

	f = kunit_kzalloc(test, sizeof(*f), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, f);
	damon_test_qsplit_init(test, f, DAMOS_MIGRATE_HOT);
	damos_apply_scheme(f->c, f->t, f->r, f->s);
	KUNIT_ASSERT_EQ(test, f->s->outcome_qsplit_run, 1U);
	KUNIT_ASSERT_NOT_NULL(test, f->s->outcome_qsplit_tail);
	/* 不再 apply，保证游标的清理由轮末完成，而非下一次复探。 */
	f->c->ops.apply_scheme = NULL;
	f->s->next_apply_sis = f->c->passed_sample_intervals + 1;
	kdamond_apply_schemes(f->c);
	KUNIT_EXPECT_EQ(test, f->s->outcome_qsplit_run, 1U);
	KUNIT_EXPECT_NOT_NULL(test, f->s->outcome_qsplit_tail);
	f->s->next_apply_sis = f->c->passed_sample_intervals;
	kdamond_apply_schemes(f->c);
	KUNIT_EXPECT_PTR_EQ(test, f->s->outcome_qsplit_tail, NULL);
	KUNIT_EXPECT_EQ(test, f->s->outcome_qsplit_run, 0U);
	KUNIT_EXPECT_EQ(test, f->s->next_apply_sis, 1020UL);
}

static void damon_test_outcome_qsplit_spatial_interaction(struct kunit *test)
{
	struct damon_test_qsplit *f;
	struct damon_region *r, *tail;
	unsigned int mode;
	u8 temporary = DAMOS_OUTCOME_F_SPLIT_HOLD | DAMOS_OUTCOME_F_TAIL_DEFER;

	f = kunit_kzalloc(test, sizeof(*f), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, f);
	damon_test_qsplit_init(test, f, DAMOS_MIGRATE_HOT);
	r = f->r;
	f->s->next_apply_sis = 1020;
	for (mode = 0; mode <= 2; mode++) {
		outcome_spatial_mode = mode;
		f->c->attrs.max_nr_regions = 3;
		KUNIT_ASSERT_EQ(test, damon_split_region_at(f->t, r, SZ_4M), 0);
		tail = damon_next_region(r);
		r->outcome[0].flags = DAMOS_OUTCOME_F_SPLIT_HOLD;
		tail->outcome[1].flags = DAMOS_OUTCOME_F_TAIL_DEFER;
		tail->outcome[1].backoff_until = 1020;
		KUNIT_EXPECT_EQ(test, damon_outcome_merge_compatible(f->c,
				r, tail), mode == 0);
		KUNIT_EXPECT_FALSE(test, damos_outcome_merge_ok(f->c, r, tail));
		damos_apply_target(f->c, f->t, SZ_8M);
		KUNIT_ASSERT_EQ(test, damon_nr_regions(f->t), 2U);
		kdamond_merge_regions(f->c, 2, SZ_8M);
		KUNIT_ASSERT_EQ(test, damon_nr_regions(f->t), 2U);

		/* 单独验证空间保护，避免 TAIL_DEFER 掩盖缺失的 M3 检查。 */
		tail->outcome[1].flags = 0;
		tail->outcome[1].backoff_until = 0;
		if (mode) {
			damos_apply_target(f->c, f->t, SZ_8M);
			KUNIT_ASSERT_EQ(test, damon_nr_regions(f->t), 2U);
			kdamond_merge_regions(f->c, 2, SZ_8M);
			KUNIT_ASSERT_EQ(test, damon_nr_regions(f->t), 2U);
		}
		tail->outcome[1].flags = DAMOS_OUTCOME_F_TAIL_DEFER;
		tail->outcome[1].backoff_until = 1020;
		/* 同时验证强制合并后的 MIXED 重建与临时标志清理。 */
		r->outcome[2].nr_obs = tail->outcome[2].nr_obs = 1;
		r->outcome[2].pass_bp = tail->outcome[2].pass_bp = 5000;
		r->outcome[2].flags = DAMOS_OUTCOME_F_MIXED |
				DAMOS_OUTCOME_F_COLD | temporary;
		tail->outcome[2].flags = temporary;
		f->c->attrs.max_nr_regions = 2;
		if (mode == 1)
			damos_apply_target(f->c, f->t, SZ_8M);
		else
			kdamond_merge_regions(f->c, 2, SZ_8M);
		KUNIT_ASSERT_EQ(test, damon_nr_regions(f->t), 1U);
		KUNIT_EXPECT_EQ(test, r->outcome[0].flags & temporary, 0);
		KUNIT_EXPECT_EQ(test, r->outcome[1].flags & temporary, 0);
		KUNIT_EXPECT_EQ(test, r->outcome[2].flags,
				DAMOS_OUTCOME_F_MIXED | DAMOS_OUTCOME_F_COLD);
		/* 为下一轮测试恢复未观测状态。 */
		damon_outcome_state_init(&r->outcome[0]);
		damon_outcome_state_init(&r->outcome[1]);
		damon_outcome_state_init(&r->outcome[2]);
	}
}

static void damon_test_outcome_qsplit_pageout_reprobe(struct kunit *test)
{
	struct damon_test_qsplit *f;
	struct damon_region *r, *tail, *next;

	f = kunit_kzalloc(test, sizeof(*f), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, f);
	damon_test_qsplit_init(test, f, DAMOS_PAGEOUT);
	KUNIT_ASSERT_TRUE(test, damos_outcome_owned(f->c, f->s));
	outcome_spatial_mode = 2;
	outcome_qsplit_stride_slices = 1;
	f->s->next_apply_sis = f->c->passed_sample_intervals;
	r = f->r;
	r->outcome[0].flags = DAMOS_OUTCOME_F_SPLIT_HOLD;
	r->outcome[1].flags = DAMOS_OUTCOME_F_SPLIT_HOLD;
	damon_do_apply_schemes(f->c, f->t, r);
	KUNIT_ASSERT_EQ(test, damon_nr_regions(f->t), 2U);
	tail = damon_next_region(r);
	KUNIT_EXPECT_EQ(test, r->outcome[0].flags, DAMOS_OUTCOME_F_COLD);
	KUNIT_EXPECT_EQ(test, tail->outcome[0].flags,
			DAMOS_OUTCOME_F_SPLIT_HOLD | DAMOS_OUTCOME_F_TAIL_DEFER);
	KUNIT_EXPECT_EQ(test, tail->outcome[0].pass_bp, 0);
	KUNIT_EXPECT_TRUE(test, damos_outcome_backed_off(f->c, tail, f->s));
	damon_do_apply_schemes(f->c, f->t, tail);
	KUNIT_ASSERT_EQ(test, damon_nr_regions(f->t), 2U);

	/* 已退避整段到期后再次切分，复制更新后的退避状态及 COLD 方向。 */
	tail->outcome[0].zero_streak = 2;
	tail->outcome[0].backoff_exp = 1;
	f->c->passed_sample_intervals = tail->outcome[0].backoff_until;
	KUNIT_EXPECT_FALSE(test, damos_outcome_backed_off(f->c, tail, f->s));
	damon_do_apply_schemes(f->c, f->t, tail);
	KUNIT_ASSERT_EQ(test, damon_nr_regions(f->t), 3U);
	next = damon_next_region(tail);
	KUNIT_EXPECT_EQ(test, tail->outcome[0].backoff_exp, 2);
	KUNIT_EXPECT_EQ(test, tail->outcome[0].backoff_until, 1100UL);
	KUNIT_EXPECT_EQ(test, next->outcome[0].backoff_until, 1100UL);
	KUNIT_EXPECT_EQ(test, next->outcome[0].backoff_exp, 2);
	KUNIT_EXPECT_EQ(test, next->outcome[0].pass_bp, 0);
	KUNIT_EXPECT_EQ(test, next->outcome[0].nr_obs, tail->outcome[0].nr_obs);
	KUNIT_EXPECT_EQ(test, next->outcome[0].zero_streak,
			tail->outcome[0].zero_streak);
	KUNIT_EXPECT_EQ(test, next->outcome[0].flags, DAMOS_OUTCOME_F_COLD);
	KUNIT_EXPECT_EQ(test, next->outcome[1].flags, DAMOS_OUTCOME_F_SPLIT_HOLD);
	KUNIT_EXPECT_PTR_EQ(test, f->s->outcome_qsplit_tail, NULL);
	KUNIT_EXPECT_EQ(test, f->s->outcome_qsplit_run, 0U);
}

static void damon_test_outcome_qsplit_cursor_lifecycle(struct kunit *test)
{
	struct damon_test_qsplit *f;
	struct damon_region *tail;
	struct damon_ctx *src;
	struct damos *scheme;
	struct damos_quota q = {};
	struct damos_watermarks w = {};

	f = kunit_kzalloc(test, sizeof(*f), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, f);
	damon_test_qsplit_init(test, f, DAMOS_MIGRATE_HOT);
	damos_apply_scheme(f->c, f->t, f->r, f->s);
	tail = damon_next_region(f->r);
	KUNIT_ASSERT_PTR_EQ(test, f->s->outcome_qsplit_tail, tail);
	f->s->next_apply_sis = 1020;
	f->c->attrs.max_nr_regions = 2;
	damos_apply_target(f->c, f->t, SZ_8M);
	KUNIT_ASSERT_EQ(test, damon_nr_regions(f->t), 1U);
	KUNIT_EXPECT_PTR_EQ(test, f->s->outcome_qsplit_tail, NULL);
	KUNIT_EXPECT_EQ(test, f->s->outcome_qsplit_run, 0U);

	damos_apply_scheme(f->c, f->t, f->r, f->s);
	KUNIT_ASSERT_NOT_NULL(test, f->s->outcome_qsplit_tail);
	src = damon_new_ctx();
	KUNIT_ASSERT_NOT_NULL(test, src);
	q.outcome_disable = true;
	scheme = damon_new_scheme(&f->s->pattern, DAMOS_MIGRATE_HOT,
			100000, &q, &w, 0);
	if (!scheme) {
		damon_destroy_ctx(src);
		KUNIT_FAIL(test, "scheme allocation failed");
		return;
	}
	damon_add_scheme(src, scheme);
	KUNIT_EXPECT_EQ(test, damon_commit_schemes(f->c, src), 0);
	KUNIT_EXPECT_PTR_EQ(test, f->s->outcome_qsplit_tail, NULL);
	KUNIT_EXPECT_EQ(test, f->s->outcome_qsplit_run, 0U);
	KUNIT_EXPECT_EQ(test, f->s->outcome_slot, DAMOS_OUTCOME_SLOT_NONE);
	damon_destroy_ctx(src);
}
#endif /* CONFIG_DAMON_OUTCOME_BACKOFF */
#endif /* CONFIG_DAMON_OUTCOME_FEEDBACK */

static struct kunit_case damon_test_cases[] = {
	KUNIT_CASE(damon_test_target),
	KUNIT_CASE(damon_test_regions),
	KUNIT_CASE(damon_test_aggregate),
	KUNIT_CASE(damon_test_split_at),
	KUNIT_CASE(damon_test_merge_two),
	KUNIT_CASE(damon_test_merge_regions_of),
	KUNIT_CASE(damon_test_split_regions_of),
	KUNIT_CASE(damon_test_split_above_half_progresses),
	KUNIT_CASE(damon_test_ops_registration),
	KUNIT_CASE(damon_test_set_regions),
	KUNIT_CASE(damon_test_update_monitoring_result),
	KUNIT_CASE(damon_test_set_attrs),
	KUNIT_CASE(damon_test_mvsum),
	KUNIT_CASE(damon_test_nr_accesses_mvsum),
	KUNIT_CASE(damos_test_new_filter),
	KUNIT_CASE(damos_test_commit_quota_goal),
	KUNIT_CASE(damos_test_commit_quota_goals),
	KUNIT_CASE(damos_test_commit_quota),
	KUNIT_CASE(damos_test_commit_dests),
	KUNIT_CASE(damos_test_commit_filter),
	KUNIT_CASE(damos_test_commit_pageout),
	KUNIT_CASE(damos_test_commit_migrate_hot),
	KUNIT_CASE(damon_test_commit_target_regions),
	KUNIT_CASE(damon_test_commit_ctx),
	KUNIT_CASE(damos_test_filter_out),
	KUNIT_CASE(damon_test_feed_loop_next_input),
	KUNIT_CASE(damon_test_set_filters_default_reject),
	KUNIT_CASE(damon_test_apply_min_nr_regions),
	KUNIT_CASE(damon_test_is_last_region),
	KUNIT_CASE(damon_test_walk_control_obsolete),
	KUNIT_CASE(damon_test_rand),
#ifdef CONFIG_DAMON_OUTCOME_FEEDBACK
	KUNIT_CASE(damon_test_outcome_quota_min_score_floor),
	KUNIT_CASE(damon_test_outcome_split_merge),
	KUNIT_CASE(damon_test_outcome_fast_merge),
#ifdef CONFIG_DAMON_OUTCOME_YIELD_HISTOGRAM
	KUNIT_CASE(damon_test_outcome_yield_histogram),
#endif
#ifdef CONFIG_DAMON_OUTCOME_BACKOFF
	KUNIT_CASE(damon_test_outcome_update_backoff),
	KUNIT_CASE(damon_test_outcome_age_reset_mode),
	KUNIT_CASE(damon_test_outcome_multi_scheme_slots),
	KUNIT_CASE(damon_test_outcome_typed_failure),
	KUNIT_CASE(damon_test_outcome_paddr_actions),
	KUNIT_CASE(damon_test_outcome_spatial_refinement),
	KUNIT_CASE(damon_test_outcome_qsplit_stride),
	KUNIT_CASE(damon_test_outcome_qsplit_reprobe),
	KUNIT_CASE(damon_test_outcome_qsplit_merge),
	KUNIT_CASE(damon_test_outcome_qsplit_round_reset),
	KUNIT_CASE(damon_test_outcome_qsplit_spatial_interaction),
	KUNIT_CASE(damon_test_outcome_qsplit_pageout_reprobe),
	KUNIT_CASE(damon_test_outcome_qsplit_cursor_lifecycle),
#endif
#endif
	{},
};

static struct kunit_suite damon_test_suite = {
	.name = "damon",
	.test_cases = damon_test_cases,
};
kunit_test_suite(damon_test_suite);

#endif /* _DAMON_CORE_TEST_H */

#endif	/* CONFIG_DAMON_KUNIT_TEST */
