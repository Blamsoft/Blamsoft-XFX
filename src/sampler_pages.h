#pragma once
#include <atomic>
#include <stdint.h>
#include <thread>

// Paged stereo buffers. A page is 16384 frames. The page table addresses
// 120 seconds at 96 kHz. The constructor primes a spare pool, and a worker
// thread keeps at least 24 spare pages. process() never allocates: a write
// only pops a page the worker already made, and copy-on-write does the same.

static const int kPageFrames = 16384;
static const int kMaxPages = 704;
static const int kPagePool = 2048;
static const int kPageQueue = 4096;
static const int kUndoLevels = 8;
static const int kRecordCapFrames = 11520000;

struct SamplerPage {
	float* left;
	float* right;
	std::atomic<int> refs;
	SamplerPage() : left(0), right(0), refs(0) {}
};

struct SamplerTable {
	SamplerPage* pages[kMaxPages];
	int frames;
	SamplerTable() : frames(0) {
		for (int i = 0; i < kMaxPages; i++)
			pages[i] = 0;
	}
};

struct SamplerStore {
	SamplerTable buf[2];
	int active;
	SamplerTable undoStack[2][kUndoLevels];
	int undoCount[2];
	SamplerTable redoStack[2][kUndoLevels];
	int redoCount[2];
	SamplerPage* pool[kPagePool];
	std::atomic<int> poolFill;
	SamplerPage* spareSlots[kPageQueue];
	std::atomic<unsigned> spareHead;
	std::atomic<unsigned> spareTail;
	SamplerPage* garbageSlots[kPageQueue];
	std::atomic<unsigned> garbageHead;
	std::atomic<unsigned> garbageTail;
	std::atomic<int> stop;
	std::atomic<int> allocsInProcess;
	std::thread worker;
	char status[32];

	SamplerStore();
	~SamplerStore();
	SamplerStore(const SamplerStore&) = delete;
	SamplerStore& operator=(const SamplerStore&) = delete;

	void clear(int buffer);
	int length(int buffer) const { return buf[buffer].frames; }
	void read(int buffer, int frame, float& l, float& r) const;
	bool write(int buffer, int frame, float l, float r);
	void setLength(int buffer, int frames);
	void pushUndo(int buffer);
	bool undo(int buffer);
	bool redo(int buffer);
	int spareCount() const;
	void stopWorker();
	void beginAudio();
	void endAudio();
	SamplerPage* popSpare();
	void pushGarbage(SamplerPage* page);

private:
	void workerMain();
	void pushSpare(SamplerPage* page);
	SamplerPage* popGarbage();
	SamplerPage* createPage();
	void setStatus(const char* text);
};
