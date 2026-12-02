#include "Common/Errors.h"
#include "GameLogic/DirectStrikeDirector.h"
#include "GameLogic/ApocalypseDirector.h"
#include "GameLogic/AodDirector.h"
#include "GameLogic/DirectStrikeStats.h"

namespace {
class RetiredModeMemoryXfer : public MemoryXfer
{
public:
	RetiredModeMemoryXfer(XferVersion version, size_t poison = (size_t)-1)
		: m_version(version), m_written(0), m_read(0), m_poison(poison) {}
	size_t readBytes() const { return m_read; }
protected:
	virtual void xferImplementation(void *data, Int bytes)
	{
		if (getXferMode() == XFER_SAVE)
		{
			if (m_written == 0) *(XferVersion *)data = m_version;
			if (m_written == m_poison)
			{
				CHECK_EQ(bytes, (Int)sizeof(UnsignedInt));
				*(UnsignedInt *)data = 0x7fffffffu;
			}
			m_written += bytes;
		}
		else m_read += bytes;
		MemoryXfer::xferImplementation(data, bytes);
	}
private:
	XferVersion m_version;
	size_t m_written, m_read, m_poison;
};
class RetiredDirectStrike : public DirectStrikeDirector { public: using DirectStrikeDirector::xfer; };
class RetiredApocalypse : public ApocalypseDirector { public: using ApocalypseDirector::xfer; };
class RetiredDirectStrikeStats : public DirectStrikeStats { public: using DirectStrikeStats::xfer; };
class RetiredAod : public AodDirector { public: using AodDirector::xfer; };

template<class Mode>
void checkRetiredVersions(Int latest, size_t firstVector)
{
	for (Int version = 1; version <= latest; ++version)
	{
		Mode before, after;
		RetiredModeMemoryXfer record((XferVersion)version);
		before.xfer(&record);
		UnsignedInt sentinel = 0x18273645u;
		record.xferUnsignedInt(&sentinel);
		record.rewind();
		after.xfer(&record);
		sentinel = 0;
		record.xferUnsignedInt(&sentinel);
		CHECK_EQ(sentinel, 0x18273645u); // the decoder stops at the next chunk, for every historical layout


		RetiredModeMemoryXfer oversized((XferVersion)version, firstVector);
		before.xfer(&oversized);
		oversized.rewind();
		Bool rejected = FALSE;
		try { after.xfer(&oversized); }
		catch (ErrorCode error) { rejected = error == ERROR_UNSUPPORTED_CONTENT; }
		CHECK(rejected);
		CHECK_EQ(oversized.readBytes(), firstVector + sizeof(UnsignedInt)); // no vector allocation or payload read
	}
}
}

TEST(retired_mode_snapshots_keep_inactive_offsets_and_refuse_nonempty_state_before_allocation)
{
	checkRetiredVersions<RetiredDirectStrikeStats>(2, sizeof(XferVersion) + 3 * sizeof(Int));
	checkRetiredVersions<RetiredDirectStrike>(12, sizeof(XferVersion)
		+ 2 * (3 * sizeof(Int) + 3 * sizeof(ObjectID) + sizeof(Bool)) + 2 * sizeof(UnsignedInt));
	checkRetiredVersions<RetiredApocalypse>(8, sizeof(XferVersion) + 2 * sizeof(Int) + 8 * sizeof(UnsignedInt));
	checkRetiredVersions<RetiredAod>(8, sizeof(XferVersion) + 4 * sizeof(Int) + 5 * sizeof(UnsignedInt));
}

#include "Common/RandomMapGenerator.h"
#include "GameLogic/AIIdentity.h"

TEST(retired_generators_refuse_instead_of_returning_a_normal_map_or_preview)
{
	const char *styles[] = { "lane", "apocalypse", "aod" };
	for (Int mode = 0; mode < 3; ++mode)
	{
		RandomMapSettings settings;
		settings.m_style = RandomMapGenerator::styleNamed(styles[mode]);
		CHECK(settings.m_style != 0); // reserved identity remains recognizable
		std::vector<char> map(1, 'x'), preview(1, 'x');
		Bool rejected = FALSE;
		try { RandomMapGenerator::generate(settings, map); }
		catch (ErrorCode error) { rejected = error == ERROR_UNSUPPORTED_CONTENT; }
		CHECK(rejected);
		CHECK(map.empty());
		rejected = FALSE;
		try { RandomMapGenerator::generatePreview(settings, preview); }
		catch (ErrorCode error) { rejected = error == ERROR_UNSUPPORTED_CONTENT; }
		CHECK(rejected);
		CHECK(preview.empty());
	}
}

TEST(retired_faction_ai_cannot_be_created_or_read_as_a_generic_identity)
{
	CHECK_EQ(AIIdentity::generalOfSide("Turkiye"), AIGENERAL_NONE);
	CHECK_EQ(AIIdentity::generalOfSide("AmericaAirForceGeneral"), AIGENERAL_USA_AIR_FORCE);
	CHECK_EQ(AIIdentity::generalOfSide("GLAStealthGeneral"), AIGENERAL_GLA_STEALTH);
	Bool rejected = FALSE;
	try { AIIdentity *identity = AIIdentity::create(NULL, "Turkiye"); delete identity; }
	catch (ErrorCode error) { rejected = error == ERROR_UNSUPPORTED_CONTENT; }
	CHECK(rejected);

	RetiredModeMemoryXfer record(2);
	XferVersion version = 2;
	record.xferVersion(&version, 2);
	Int general = AIGENERAL_TURKIYE;
	record.xferInt(&general);
	UnsignedInt moves = 0;
	record.xferUnsignedInt(&moves);
	record.rewind();
	AIIdentity identity(NULL, AIGENERAL_USA);
	rejected = FALSE;
	try { identity.xfer(&record); }
	catch (ErrorCode error) { rejected = error == ERROR_UNSUPPORTED_CONTENT; }
	CHECK(rejected);
	CHECK_EQ(record.readBytes(), sizeof(XferVersion) + sizeof(Int));
}
