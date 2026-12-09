/* SPDX-License-Identifier: GPL-2.0 */
#undef TRACE_SYSTEM
#define TRACE_SYSTEM damon

#if !defined(_TRACE_DAMON_H) || defined(TRACE_HEADER_MULTI_READ)
#define _TRACE_DAMON_H

#include <linux/damon.h>
#include <linux/types.h>
#include <linux/tracepoint.h>

TRACE_EVENT(damos_stat_after_apply_interval,

	TP_PROTO(unsigned int context_idx, unsigned int scheme_idx,
		struct damos_stat *stat),

	TP_ARGS(context_idx, scheme_idx, stat),

	TP_STRUCT__entry(
		__field(unsigned int, context_idx)
		__field(unsigned int, scheme_idx)
		__field(unsigned long, nr_tried)
		__field(unsigned long, sz_tried)
		__field(unsigned long, nr_applied)
		__field(unsigned long, sz_applied)
		__field(unsigned long, sz_ops_filter_passed)
		__field(unsigned long, qt_exceeds)
		__field(unsigned long, nr_snapshots)
	),

	TP_fast_assign(
		__entry->context_idx = context_idx;
		__entry->scheme_idx = scheme_idx;
		__entry->nr_tried = stat->nr_tried;
		__entry->sz_tried = stat->sz_tried;
		__entry->nr_applied = stat->nr_applied;
		__entry->sz_applied = stat->sz_applied;
		__entry->sz_ops_filter_passed = stat->sz_ops_filter_passed;
		__entry->qt_exceeds = stat->qt_exceeds;
		__entry->nr_snapshots = stat->nr_snapshots;
	),

	TP_printk("ctx_idx=%u scheme_idx=%u nr_tried=%lu sz_tried=%lu "
			"nr_applied=%lu sz_applied=%lu sz_ops_filter_passed=%lu "
			"qt_exceeds=%lu nr_snapshots=%lu",
			__entry->context_idx, __entry->scheme_idx,
			__entry->nr_tried, __entry->sz_tried,
			__entry->nr_applied, __entry->sz_applied,
			__entry->sz_ops_filter_passed, __entry->qt_exceeds,
			__entry->nr_snapshots)
);

TRACE_EVENT(damos_esz,

	TP_PROTO(unsigned int context_idx, unsigned int scheme_idx,
		unsigned long esz),

	TP_ARGS(context_idx, scheme_idx, esz),

	TP_STRUCT__entry(
		__field(unsigned int, context_idx)
		__field(unsigned int, scheme_idx)
		__field(unsigned long, esz)
	),

	TP_fast_assign(
		__entry->context_idx = context_idx;
		__entry->scheme_idx = scheme_idx;
		__entry->esz = esz;
	),

	TP_printk("ctx_idx=%u scheme_idx=%u esz=%lu",
			__entry->context_idx, __entry->scheme_idx,
			__entry->esz)
);

TRACE_EVENT_CONDITION(damos_before_apply,

	TP_PROTO(unsigned int context_idx, unsigned int scheme_idx,
		unsigned int target_idx, struct damon_region *r,
		unsigned int nr_accesses, unsigned int nr_regions,
		bool do_trace),

	TP_ARGS(context_idx, scheme_idx, target_idx, r, nr_accesses,
		nr_regions, do_trace),

	TP_CONDITION(do_trace),

	TP_STRUCT__entry(
		__field(unsigned int, context_idx)
		__field(unsigned int, scheme_idx)
		__field(unsigned long, target_idx)
		__field(unsigned long, start)
		__field(unsigned long, end)
		__field(unsigned int, nr_accesses)
		__field(unsigned int, age)
		__field(unsigned int, nr_regions)
	),

	TP_fast_assign(
		__entry->context_idx = context_idx;
		__entry->scheme_idx = scheme_idx;
		__entry->target_idx = target_idx;
		__entry->start = r->ar.start;
		__entry->end = r->ar.end;
		__entry->nr_accesses = nr_accesses;
		__entry->age = r->age;
		__entry->nr_regions = nr_regions;
	),

	TP_printk("ctx_idx=%u scheme_idx=%u target_idx=%lu nr_regions=%u %lu-%lu: %u %u",
			__entry->context_idx, __entry->scheme_idx,
			__entry->target_idx, __entry->nr_regions,
			__entry->start, __entry->end,
			__entry->nr_accesses, __entry->age)
);

TRACE_EVENT(damon_monitor_intervals_tune,

	TP_PROTO(unsigned long sample_us),

	TP_ARGS(sample_us),

	TP_STRUCT__entry(
		__field(unsigned long, sample_us)
	),

	TP_fast_assign(
		__entry->sample_us = sample_us;
	),

	TP_printk("sample_us=%lu", __entry->sample_us)
);

TRACE_EVENT_CONDITION(damon_region_aggregated,

	TP_PROTO(unsigned int target_id, struct damon_region *r,
		unsigned int nr_regions, unsigned int nr_probes),

	TP_ARGS(target_id, r, nr_regions, nr_probes),

	TP_CONDITION(nr_probes > 0),

	TP_STRUCT__entry(
		__field(unsigned long, target_id)
		__field(unsigned long, start)
		__field(unsigned long, end)
		__field(unsigned int, nr_regions)
		__field(unsigned int, nr_accesses)
		__field(unsigned int, age)
		__dynamic_array(unsigned char, probe_hits, nr_probes)
	),

	TP_fast_assign(
		__entry->target_id = target_id;
		__entry->start = r->ar.start;
		__entry->end = r->ar.end;
		__entry->nr_regions = nr_regions;
		__entry->nr_accesses = r->nr_accesses;
		__entry->age = r->age;
		memcpy(__get_dynamic_array(probe_hits), r->probe_hits,
			sizeof(*r->probe_hits) * nr_probes);
	),

	TP_printk("target_id=%lu nr_regions=%u %lu-%lu: %u %u probe_hits=%s",
			__entry->target_id, __entry->nr_regions,
			__entry->start, __entry->end,
			__entry->nr_accesses, __entry->age,
			__print_hex(__get_dynamic_array(probe_hits),
				__get_dynamic_array_len(probe_hits)))
);

TRACE_EVENT(damon_aggregated,

	TP_PROTO(unsigned int target_id, struct damon_region *r,
		unsigned int nr_regions),

	TP_ARGS(target_id, r, nr_regions),

	TP_STRUCT__entry(
		__field(unsigned long, target_id)
		__field(unsigned int, nr_regions)
		__field(unsigned long, start)
		__field(unsigned long, end)
		__field(unsigned int, nr_accesses)
		__field(unsigned int, age)
	),

	TP_fast_assign(
		__entry->target_id = target_id;
		__entry->nr_regions = nr_regions;
		__entry->start = r->ar.start;
		__entry->end = r->ar.end;
		__entry->nr_accesses = r->nr_accesses;
		__entry->age = r->age;
	),

	TP_printk("target_id=%lu nr_regions=%u %lu-%lu: %u %u",
			__entry->target_id, __entry->nr_regions,
			__entry->start, __entry->end,
			__entry->nr_accesses, __entry->age)
);

TRACE_EVENT(damos_outcome_update,

	TP_PROTO(unsigned long start, unsigned long end,
		 unsigned long sz_tried, unsigned long sz_passed,
		 unsigned long sz_applied, unsigned int pass_bp,
		 unsigned int zero_streak, unsigned int backoff_exp,
		 unsigned long backoff_until, unsigned int slot,
		 unsigned int fail_class),

	TP_ARGS(start, end, sz_tried, sz_passed, sz_applied, pass_bp,
		zero_streak, backoff_exp, backoff_until, slot, fail_class),

	TP_STRUCT__entry(
		__field(unsigned long, start)
		__field(unsigned long, end)
		__field(unsigned long, sz_tried)
		__field(unsigned long, sz_passed)
		__field(unsigned long, sz_applied)
		__field(unsigned int, pass_bp)
		__field(unsigned int, zero_streak)
		__field(unsigned int, backoff_exp)
		__field(unsigned long, backoff_until)
		__field(unsigned int, slot)
		__field(unsigned int, fail_class)
	),

	TP_fast_assign(
		__entry->start = start;
		__entry->end = end;
		__entry->sz_tried = sz_tried;
		__entry->sz_passed = sz_passed;
		__entry->sz_applied = sz_applied;
		__entry->pass_bp = pass_bp;
		__entry->zero_streak = zero_streak;
		__entry->backoff_exp = backoff_exp;
		__entry->backoff_until = backoff_until;
		__entry->slot = slot;
		__entry->fail_class = fail_class;
	),

	TP_printk("%lu-%lu tried=%lu passed=%lu applied=%lu pass_bp=%u streak=%u exp=%u until=%lu slot=%u fail_class=%u",
		  __entry->start, __entry->end, __entry->sz_tried,
		  __entry->sz_passed, __entry->sz_applied, __entry->pass_bp,
		  __entry->zero_streak, __entry->backoff_exp,
		  __entry->backoff_until, __entry->slot, __entry->fail_class)
);

TRACE_EVENT(damos_outcome_skip,

	TP_PROTO(unsigned long start, unsigned long end,
		 unsigned long backoff_until, unsigned long passed_sis,
		 unsigned int slot),

	TP_ARGS(start, end, backoff_until, passed_sis, slot),

	TP_STRUCT__entry(
		__field(unsigned long, start)
		__field(unsigned long, end)
		__field(unsigned long, backoff_until)
		__field(unsigned long, passed_sis)
		__field(unsigned int, slot)
	),

	TP_fast_assign(
		__entry->start = start;
		__entry->end = end;
		__entry->backoff_until = backoff_until;
		__entry->passed_sis = passed_sis;
		__entry->slot = slot;
	),

	TP_printk("%lu-%lu until=%lu now=%lu slot=%u",
		  __entry->start, __entry->end, __entry->backoff_until,
		  __entry->passed_sis, __entry->slot)
);

TRACE_EVENT(damos_outcome_quota,

	TP_PROTO(unsigned int raw_min_score, unsigned int eff_min_score,
		 unsigned long raw_total_sz, unsigned long eff_total_sz,
		 unsigned int nr_backed_off, unsigned int slot),

	TP_ARGS(raw_min_score, eff_min_score, raw_total_sz, eff_total_sz,
		nr_backed_off, slot),

	TP_STRUCT__entry(
		__field(unsigned int, raw_min_score)
		__field(unsigned int, eff_min_score)
		__field(unsigned long, raw_total_sz)
		__field(unsigned long, eff_total_sz)
		__field(unsigned int, nr_backed_off)
		__field(unsigned int, slot)
	),

	TP_fast_assign(
		__entry->raw_min_score = raw_min_score;
		__entry->eff_min_score = eff_min_score;
		__entry->raw_total_sz = raw_total_sz;
		__entry->eff_total_sz = eff_total_sz;
		__entry->nr_backed_off = nr_backed_off;
		__entry->slot = slot;
	),

	TP_printk("raw_min=%u eff_min=%u raw_sz=%lu eff_sz=%lu backed_off=%u slot=%u",
		  __entry->raw_min_score, __entry->eff_min_score,
		  __entry->raw_total_sz, __entry->eff_total_sz,
		  __entry->nr_backed_off, __entry->slot)
);

TRACE_EVENT(damos_outcome_split,

	TP_PROTO(unsigned long start, unsigned long mid, unsigned long end,
		 unsigned int pass_bp, unsigned int slot),

	TP_ARGS(start, mid, end, pass_bp, slot),

	TP_STRUCT__entry(
		__field(unsigned long, start)
		__field(unsigned long, mid)
		__field(unsigned long, end)
		__field(unsigned int, pass_bp)
		__field(unsigned int, slot)
	),

	TP_fast_assign(
		__entry->start = start;
		__entry->mid = mid;
		__entry->end = end;
		__entry->pass_bp = pass_bp;
		__entry->slot = slot;
	),

	TP_printk("%lu-%lu-%lu pass_bp=%u slot=%u",
		  __entry->start, __entry->mid, __entry->end,
		  __entry->pass_bp, __entry->slot)
);

#endif /* _TRACE_DAMON_H */

/* This part must be outside protection */
#include <trace/define_trace.h>
