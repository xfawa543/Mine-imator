#include "World.hpp"

#include <QTimer>

namespace CppProject
{
	RegionLoader::RegionLoader()
	{
		QTimer* timer = new QTimer(this);
		timer->setInterval(50);
		timer->connect(timer, &QTimer::timeout, this, &RegionLoader::UpdateLoadRegions);
		timer->start();

		QThread* thread = new QThread;
		StringType::AddQThread(thread);
		QObject::moveToThread(thread);
		thread->start();
	}

	void RegionLoader::UpdateLoadRegions()
	{
		// S82 FIX: Open()/Close() delete/rebuild World::regions on the main
		// thread while this pass runs - hold the mutex for the whole pass.
		// The worker checks `active` per region, so a main-thread Close()
		// waits at most one region step instead of racing the deletes.
		QMutexLocker lock(&World::regionsMutex);

		// Load regions
		for (Region* region : World::regions)
		{
			if (!active) // Set on main thread
				break;
			if (region->loadStatus == Region::LOADING)
				region->Load();
			if (region->unload)
				region->Unload();
		}

		for (Region* region : World::regions)
		{
			if (!active) // Set on main thread
				break;
			if (region->meshStatus == Region::UPDATE_MESH)
				region->UpdateMesh();
		}

		lock.unlock();
		emit UpdateDone();
	}
}