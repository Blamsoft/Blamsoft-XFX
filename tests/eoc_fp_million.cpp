#include <cmath>
#include <cstdio>
int main() {
	long trials = 0;
	int stalls = 0;
	for (int li = 0; li < 50; li++) {
		int length = 1500 + li * 37;
		for (int si = 0; si < 200; si++) {
			float speed = 0.50f + 0.45f * (float)si / 199.f;
			for (int ri = 0; ri < 100; ri++) {
				float ratio = 0.50f + 0.50f * (float)ri / 99.f;
				float usedRate = speed * ratio;
				float step = std::fabs(usedRate);
				if (step < 1e-4f)
					step = 1e-4f;
				double played = 0.0;
				int limit = (int)((double)length / (double)step) + 4;
				bool ended = false;
				for (int n = 0; n < limit; n++) {
					double before = played;
					played += (double)step;
					if (!(played > before) || played >= (double)length - (double)step) {
						ended = true;
						break;
					}
				}
				trials++;
				if (!ended)
					stalls++;
			}
		}
	}
	std::printf("trials %ld stalls %d\n", trials, stalls);
	return stalls ? 1 : 0;
}
