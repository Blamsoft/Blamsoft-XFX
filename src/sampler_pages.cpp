#include "sampler_pages.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>

static void zeroPage(SamplerPage* page) {
	std::memset(page->left, 0, sizeof(float) * kPageFrames);
	std::memset(page->right, 0, sizeof(float) * kPageFrames);
}

struct StoreRegistry {
	SamplerStore* stores[64];
	int count;
	std::mutex mu;
	StoreRegistry() : count(0) {
		for (int i = 0; i < 64; i++)
			stores[i] = 0;
	}
};

static StoreRegistry& storeRegistry() {
	static StoreRegistry registry;
	return registry;
}

static void stopRegisteredStores() {
	StoreRegistry& registry = storeRegistry();
	SamplerStore* copy[64];
	int n = 0;
	{
		std::lock_guard<std::mutex> lock(registry.mu);
		n = registry.count;
		for (int i = 0; i < n; i++)
			copy[i] = registry.stores[i];
	}
	for (int i = 0; i < n; i++) {
		if (copy[i])
			copy[i]->stopWorker();
	}
}

static void registerStore(SamplerStore* store) {
	StoreRegistry& registry = storeRegistry();
	std::lock_guard<std::mutex> lock(registry.mu);
	static bool armed = false;
	if (!armed) {
		::atexit(stopRegisteredStores);
		armed = true;
	}
	if (registry.count < 64)
		registry.stores[registry.count++] = store;
}

static void unregisterStore(SamplerStore* store) {
	StoreRegistry& registry = storeRegistry();
	std::lock_guard<std::mutex> lock(registry.mu);
	for (int i = 0; i < registry.count; i++) {
		if (registry.stores[i] != store)
			continue;
		registry.stores[i] = registry.stores[registry.count - 1];
		registry.stores[registry.count - 1] = 0;
		registry.count--;
		return;
	}
}

void SamplerStore::setStatus(const char* text) {
	std::snprintf(status, sizeof(status), "%s", text ? text : "");
}

static int& audioThreadFlag() {
	static thread_local int flag = 0;
	return flag;
}

void SamplerStore::beginAudio() { audioThreadFlag() = 1; }
void SamplerStore::endAudio() { audioThreadFlag() = 0; }

SamplerPage* SamplerStore::createPage() {
	// The audio thread must not allocate. The worker and file load may.
	if (audioThreadFlag()) {
		allocsInProcess.fetch_add(1);
		setStatus("NO MEMORY");
		return 0;
	}
	float* left = new (std::nothrow) float[kPageFrames];
	float* right = new (std::nothrow) float[kPageFrames];
	if (!left || !right) {
		delete[] left;
		delete[] right;
		setStatus("NO MEMORY");
		return 0;
	}
	SamplerPage* page = new (std::nothrow) SamplerPage();
	if (!page) {
		delete[] left;
		delete[] right;
		setStatus("NO MEMORY");
		return 0;
	}
	page->left = left;
	page->right = right;
	page->refs.store(0);
	zeroPage(page);
	return page;
}

SamplerStore::SamplerStore()
	: active(0), poolFill(0), spareHead(0), spareTail(0), garbageHead(0), garbageTail(0), stop(0), allocsInProcess(0) {
	for (int b = 0; b < 2; b++) {
		undoCount[b] = 0;
		redoCount[b] = 0;
	}
	status[0] = 0;
	for (int i = 0; i < kPagePool; i++)
		pool[i] = 0;
	for (int i = 0; i < kPageQueue; i++) {
		spareSlots[i] = 0;
		garbageSlots[i] = 0;
	}
	int primed = 0;
	for (int i = 0; i < 32; i++) {
		SamplerPage* page = createPage();
		if (!page)
			break;
		pool[primed] = page;
		spareSlots[primed] = page;
		primed++;
	}
	poolFill.store(primed);
	spareTail.store((unsigned)primed);
	registerStore(this);
	worker = std::thread(&SamplerStore::workerMain, this);
}

void SamplerStore::stopWorker() {
	stop.store(1);
	if (worker.joinable())
		worker.join();
}

SamplerStore::~SamplerStore() {
	stopWorker();
	unregisterStore(this);
	int n = poolFill.load();
	for (int i = 0; i < n; i++) {
		if (!pool[i])
			continue;
		delete[] pool[i]->left;
		delete[] pool[i]->right;
		delete pool[i];
		pool[i] = 0;
	}
}

void SamplerStore::workerMain() {
	while (!stop.load()) {
		for (;;) {
			SamplerPage* page = popGarbage();
			if (!page)
				break;
			page->refs.store(0);
			pushSpare(page);
		}
		unsigned head = spareHead.load();
		unsigned tail = spareTail.load();
		int available = (int)(tail - head);
		int filled = poolFill.load();
		if (available < 24 && filled < kPagePool) {
			SamplerPage* page = createPage();
			if (page) {
				pool[filled] = page;
				poolFill.store(filled + 1);
				pushSpare(page);
			}
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
}

int SamplerStore::spareCount() const {
	unsigned head = spareHead.load();
	unsigned tail = spareTail.load();
	return (int)(tail - head);
}

SamplerPage* SamplerStore::popSpare() {
	unsigned head = spareHead.load();
	unsigned tail = spareTail.load();
	if (head == tail)
		return 0;
	SamplerPage* page = spareSlots[head & (kPageQueue - 1)];
	spareHead.store(head + 1);
	return page;
}

void SamplerStore::pushSpare(SamplerPage* page) {
	if (!page)
		return;
	unsigned tail = spareTail.load();
	unsigned head = spareHead.load();
	if (tail - head >= kPageQueue - 1)
		return;
	spareSlots[tail & (kPageQueue - 1)] = page;
	spareTail.store(tail + 1);
}

void SamplerStore::pushGarbage(SamplerPage* page) {
	if (!page)
		return;
	unsigned tail = garbageTail.load();
	unsigned head = garbageHead.load();
	if (tail - head >= kPageQueue - 1)
		return;
	garbageSlots[tail & (kPageQueue - 1)] = page;
	garbageTail.store(tail + 1);
}

SamplerPage* SamplerStore::popGarbage() {
	unsigned head = garbageHead.load();
	unsigned tail = garbageTail.load();
	if (head == tail)
		return 0;
	SamplerPage* page = garbageSlots[head & (kPageQueue - 1)];
	garbageHead.store(head + 1);
	return page;
}

static void retainTable(SamplerTable& table) {
	for (int i = 0; i < kMaxPages; i++) {
		if (table.pages[i])
			table.pages[i]->refs.fetch_add(1);
	}
}

static void releaseTable(SamplerStore* store, SamplerTable& table) {
	for (int i = 0; i < kMaxPages; i++) {
		SamplerPage* page = table.pages[i];
		table.pages[i] = 0;
		if (!page)
			continue;
		int previous = page->refs.fetch_sub(1);
		if (previous <= 1)
			store->pushGarbage(page);
	}
	table.frames = 0;
}

void SamplerStore::clear(int buffer) {
	if (buffer < 0 || buffer > 1)
		return;
	releaseTable(this, buf[buffer]);
	for (int i = 0; i < undoCount[buffer]; i++)
		releaseTable(this, undoStack[buffer][i]);
	for (int i = 0; i < redoCount[buffer]; i++)
		releaseTable(this, redoStack[buffer][i]);
	undoCount[buffer] = 0;
	redoCount[buffer] = 0;
}

void SamplerStore::read(int buffer, int frame, float& l, float& r) const {
	l = 0.f;
	r = 0.f;
	if (buffer < 0 || buffer > 1 || frame < 0 || frame >= buf[buffer].frames)
		return;
	int pageIndex = frame / kPageFrames;
	int offset = frame - pageIndex * kPageFrames;
	if (pageIndex < 0 || pageIndex >= kMaxPages)
		return;
	SamplerPage* page = buf[buffer].pages[pageIndex];
	if (!page)
		return;
	l = page->left[offset];
	r = page->right[offset];
}

bool SamplerStore::write(int buffer, int frame, float l, float r) {
	if (buffer < 0 || buffer > 1 || frame < 0 || frame >= kMaxPages * kPageFrames)
		return false;
	int pageIndex = frame / kPageFrames;
	int offset = frame - pageIndex * kPageFrames;
	SamplerPage* page = buf[buffer].pages[pageIndex];
	if (!page) {
		page = popSpare();
		if (!page && !audioThreadFlag())
			page = createPage();
		if (!page) {
			setStatus("NO MEMORY");
			return false;
		}
		zeroPage(page);
		page->refs.store(1);
		buf[buffer].pages[pageIndex] = page;
	}
	else if (page->refs.load() > 1) {
		SamplerPage* copy = popSpare();
		if (!copy && !audioThreadFlag())
			copy = createPage();
		if (!copy) {
			setStatus("NO MEMORY");
			return false;
		}
		std::memcpy(copy->left, page->left, sizeof(float) * kPageFrames);
		std::memcpy(copy->right, page->right, sizeof(float) * kPageFrames);
		copy->refs.store(1);
		int previous = page->refs.fetch_sub(1);
		if (previous <= 1)
			pushGarbage(page);
		buf[buffer].pages[pageIndex] = copy;
		page = copy;
	}
	page->left[offset] = l;
	page->right[offset] = r;
	if (frame >= buf[buffer].frames)
		buf[buffer].frames = frame + 1;
	return true;
}

void SamplerStore::setLength(int buffer, int frames) {
	if (buffer < 0 || buffer > 1)
		return;
	if (frames < 0)
		frames = 0;
	if (frames > kMaxPages * kPageFrames)
		frames = kMaxPages * kPageFrames;
	buf[buffer].frames = frames;
}

void SamplerStore::pushUndo(int buffer) {
	if (buffer < 0 || buffer > 1)
		return;
	if (undoCount[buffer] == kUndoLevels) {
		releaseTable(this, undoStack[buffer][0]);
		for (int i = 1; i < kUndoLevels; i++)
			undoStack[buffer][i - 1] = undoStack[buffer][i];
		undoStack[buffer][kUndoLevels - 1] = SamplerTable();
		undoCount[buffer] = kUndoLevels - 1;
	}
	undoStack[buffer][undoCount[buffer]] = buf[buffer];
	retainTable(undoStack[buffer][undoCount[buffer]]);
	undoCount[buffer]++;
	for (int i = 0; i < redoCount[buffer]; i++)
		releaseTable(this, redoStack[buffer][i]);
	redoCount[buffer] = 0;
}

bool SamplerStore::undo(int buffer) {
	if (buffer < 0 || buffer > 1 || undoCount[buffer] <= 0) {
		setStatus("NO UNDO");
		return false;
	}
	SamplerTable previous = buf[buffer];
	if (redoCount[buffer] < kUndoLevels) {
		redoStack[buffer][redoCount[buffer]] = previous;
		retainTable(redoStack[buffer][redoCount[buffer]]);
		redoCount[buffer]++;
	}
	undoCount[buffer]--;
	buf[buffer] = undoStack[buffer][undoCount[buffer]];
	undoStack[buffer][undoCount[buffer]] = SamplerTable();
	releaseTable(this, previous);
	setStatus("");
	return true;
}

bool SamplerStore::redo(int buffer) {
	if (buffer < 0 || buffer > 1 || redoCount[buffer] <= 0)
		return false;
	SamplerTable previous = buf[buffer];
	if (undoCount[buffer] == kUndoLevels) {
		releaseTable(this, undoStack[buffer][0]);
		for (int i = 1; i < kUndoLevels; i++)
			undoStack[buffer][i - 1] = undoStack[buffer][i];
		undoStack[buffer][kUndoLevels - 1] = SamplerTable();
		undoCount[buffer] = kUndoLevels - 1;
	}
	undoStack[buffer][undoCount[buffer]] = previous;
	retainTable(undoStack[buffer][undoCount[buffer]]);
	undoCount[buffer]++;
	redoCount[buffer]--;
	buf[buffer] = redoStack[buffer][redoCount[buffer]];
	redoStack[buffer][redoCount[buffer]] = SamplerTable();
	releaseTable(this, previous);
	return true;
}
