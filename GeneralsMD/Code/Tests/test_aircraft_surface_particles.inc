#include "Common/XferSave.h"
#include "Common/XferLoad.h"
#include "GameClient/AircraftEffects.h"

// Exercise actual particle instances rather than relying on shared template names.
TEST(aircraft_surface_particles_live_toggle_is_selective_and_clears_descendants)
{
	GlobalData *savedData = TheWritableGlobalData;
	TheWritableGlobalData = NEW GlobalData;
	TheWritableGlobalData->m_useFX = TRUE;
	TheWritableGlobalData->m_aircraftSurfaceEffects = TRUE;
	GameClient *savedClient = TheGameClient;
	TheGameClient = getTestGameClient();
	ParticleSystemManager *savedManager = TheParticleSystemManager;
	{
		TestParticleSystemManager mgr;
		TheParticleSystemManager = &mgr;
		ParticleSystemTemplate *shared = mgr.newTemplate(AsciiString("SharedAircraftAndVehicleSmoke"));
		ParticleSystem *wash = mgr.createParticleSystem(shared, FALSE);
		ParticleSystem *ordinary = mgr.createParticleSystem(shared, FALSE);
		ParticleSystem *slave = mgr.createParticleSystem(shared, FALSE);
		wash->setSlave(slave);
		slave->setMaster(wash);
		wash->setAircraftSurfaceEffect();
		// A later slave models descendants built after the logic tick's deferred shell.
		ParticleSystem *lateSlave = mgr.createParticleSystem(shared, FALSE);
		slave->setSlave(lateSlave);
		lateSlave->setMaster(slave);
		CHECK(wash->isSaveable() && slave->isSaveable() && lateSlave->isSaveable());
		CHECK(ordinary->isSaveable());
		ParticleInfo particle;
		particle.m_lifetime = 100;
		CHECK(newInstance(Particle)(wash, &particle) != NULL);
		CHECK(newInstance(Particle)(ordinary, &particle) != NULL);
		CHECK_EQ(mgr.getParticleCount(), 2u);
		wash->setInitialDelay(100);
		ordinary->setInitialDelay(100);
		slave->setInitialDelay(100);
		lateSlave->setInitialDelay(100);
		TheWritableGlobalData->m_aircraftSurfaceEffects = FALSE;
		CHECK(!wash->update(0));
		CHECK(!slave->update(0));
		CHECK(!lateSlave->update(0));
		CHECK(ordinary->update(0));
		// The manager deletes instances whose update returns false, clearing existing particles too.
		wash->deleteInstance();
		slave->deleteInstance();
		lateSlave->deleteInstance();
		CHECK_EQ(mgr.getParticleCount(), 1u);
		CHECK_EQ(mgr.getParticleSystemCount(), 1u);
		CHECK_EQ(ordinary->getInitialDelayLeft(), 99u);
		TheWritableGlobalData->m_aircraftSurfaceEffects = TRUE;
		ParticleSystem *resumed = mgr.createParticleSystem(shared, FALSE);
		resumed->setAircraftSurfaceEffect();
		resumed->setInitialDelay(100);
		CHECK(resumed->update(0));
		CHECK_EQ(resumed->getInitialDelayLeft(), 99u);
		resumed->deleteInstance();
		ordinary->deleteInstance();
		CHECK_EQ(mgr.getParticleCount(), 0u);

		// A saveable OCL crash emitter must still exist after a save/load with effects on,
		// and retain its ownership for a later live switch off.
		ParticleSystem *saved = mgr.createParticleSystem(shared, FALSE);
		saved->setAircraftSurfaceEffect();
		saved->setInitialDelay(100);
		XferSave save;
		save.openInMemory(AsciiString("AircraftSurfaceParticles"), 1024);
		save.xferSnapshot(saved);
		std::vector<char> bytes;
		save.takeMemory(bytes);
		CHECK_EQ((unsigned char)bytes[0], 2u);
		saved->deleteInstance();
		const std::string path = (std::filesystem::temp_directory_path() / "zh_aircraft_surface_particles.bin").string();
		for (unsigned version = 2; version > 0; --version)
		{
			if (version == 1)
			{
				bytes[0] = 1;
				bytes.resize(bytes.size() - sizeof(Bool)); // Version 1 ended before the ownership field.
			}
			{ std::ofstream file(path, std::ios::binary); file.write(bytes.data(), bytes.size()); }
			// A direct load shell is registered by ParticleSystemManager::xfer after it
			// restores the ID. Use the manager here so the isolated snapshot has that ownership.
			ParticleSystem *loaded = mgr.createParticleSystem(shared, FALSE);
			XferLoad load;
			load.setOptions(XO_NO_POST_PROCESSING);
			load.open(AsciiString(path.c_str()));
			load.xferSnapshot(loaded);
			load.close();
			CHECK(loaded->isSaveable());
			TheWritableGlobalData->m_aircraftSurfaceEffects = FALSE;
			CHECK_EQ(loaded->update(0), version == 1); // Unknown legacy provenance stays independent.
			loaded->deleteInstance();
		}
		std::filesystem::remove(path);

		// Client-sync cleanup also runs before the Classic/no-logic early return,
		// so paused or repeated logic frames cannot leave old tagged particles visible.
		GameLogic *savedLogic = TheGameLogic;
		TheGameLogic = NULL;
		TheWritableGlobalData->m_classicGraphics = TRUE;
		TheWritableGlobalData->m_aircraftSurfaceEffects = TRUE;
		AircraftEffects_reset();
		ParticleSystem *pausedWash = mgr.createParticleSystem(shared, FALSE);
		pausedWash->setAircraftSurfaceEffect();
		const ParticleSystemID pausedID = pausedWash->getSystemID();
		ParticleSystem *pausedOrdinary = mgr.createParticleSystem(shared, FALSE);
		TheWritableGlobalData->m_aircraftSurfaceEffects = FALSE;
		AircraftEffects_update();
		CHECK(mgr.findParticleSystem(pausedID) == NULL);
		CHECK_EQ(mgr.getParticleSystemCount(), 1u);
		AircraftEffects_update();
		CHECK_EQ(mgr.getParticleSystemCount(), 1u);
		TheWritableGlobalData->m_aircraftSurfaceEffects = TRUE;
		AircraftEffects_update();
		ParticleSystem *secondWash = mgr.createParticleSystem(shared, FALSE);
		secondWash->setAircraftSurfaceEffect();
		TheWritableGlobalData->m_aircraftSurfaceEffects = FALSE;
		AircraftEffects_update();
		CHECK_EQ(mgr.getParticleSystemCount(), 1u);
		pausedOrdinary->deleteInstance();
		TheGameLogic = savedLogic;
		AircraftEffects_reset();
	}
	TheParticleSystemManager = savedManager;
	TheGameClient = savedClient;
	delete TheWritableGlobalData;
	TheWritableGlobalData = savedData;
}
