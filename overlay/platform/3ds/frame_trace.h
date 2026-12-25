#pragma once

#include <cstdio>
#include <cstdint>

// Buffered CPU-side frame timing. Stage names point to static probe case names.
class FrameTrace {
	struct Sample {
		const char *stage;
		uint64_t work_us;
		uint64_t total_us;
	};
	Sample samples[120];
	unsigned count = 0;
	uint64_t previous_start = 0;
	uint64_t previous_work = 0;
	const char *previous_stage = nullptr;
	FILE *file = nullptr;

public:
	void start(const char *p_path) {
		if (file) {
			return;
		}
		file = fopen(p_path, "w");
		if (file) {
			fprintf(file, "scene,phase,work_ms,total_ms,frame_ms\n");
			fflush(file);
		}
	}

	void record(const char *p_stage, uint64_t p_start, uint64_t p_end) {
		if (!file || !p_stage) {
			return;
		}
		if (previous_stage == p_stage && p_start > previous_start && p_end >= p_start) {
			samples[count++] = { p_stage, previous_work, p_start - previous_start };
			if (count == 120) {
				flush();
			}
		}
		previous_start = p_start;
		previous_work = p_end - p_start;
		previous_stage = p_stage;
	}

	void flush() {
		if (!file) {
			return;
		}
		for (unsigned i = 0; i < count; i++) {
			const double work = samples[i].work_us / 1000.0;
			const double total = samples[i].total_us / 1000.0;
			fprintf(file, "%s,%s,%.3f,%.3f,%.3f\n", samples[i].stage, samples[i].stage, work, total, total);
		}
		count = 0;
		fflush(file);
	}

	~FrameTrace() {
		if (file) {
			flush();
			fclose(file);
		}
	}
};
