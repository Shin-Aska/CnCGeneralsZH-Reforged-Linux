#include "Common/Upgrade.h"

namespace {
// The real save format uses a byte length followed by the upgrade name bytes.
class LegacyUpgradeMemoryXfer : public MemoryXfer
{
public:
	virtual void xferAsciiString(AsciiString *value)
	{
		UnsignedByte length = value->getLength();
		xferUnsignedByte(&length);
		if (getXferMode() == XFER_SAVE)
			xferUser((void *)value->str(), length);
		else
		{
			Char bytes[256];
			xferUser(bytes, length);
			bytes[length] = 0;
			value->set(bytes);
		}
	}
};
}

TEST(legacy_visual_upgrade_instance_consumes_its_exact_layout_without_registering_a_provider)
{
	CHECK(bootOnce());
	CHECK(Upgrade_isRetiredVisualMarker("Upgrade_PowerProp_Paladin1"));
	CHECK(Upgrade_isRetiredVisualMarker("Upgrade_PowerProp_GPSScrambler1"));
	CHECK(!Upgrade_isRetiredVisualMarker("Upgrade_PowerProp_Paladin1Gameplay"));
	CHECK(!Upgrade_isRetiredVisualMarker("Upgrade_PowerProp_MapAuthorPower"));
	CHECK(!Upgrade_isRetiredVisualMarker("Upgrade_TurkiyeMptRifles"));
	CHECK(!Upgrade_isRetiredVisualMarker("Upgrade_AmericaRadar"));

	for (Int state = UPGRADE_STATUS_INVALID; state <= UPGRADE_STATUS_COMPLETE; ++state)
	{
		LegacyUpgradeMemoryXfer record;
		XferVersion version = 1;
		record.xferVersion(&version, 1);
		UpgradeStatusType status = (UpgradeStatusType)state;
		record.xferUser(&status, sizeof(status));
		UnsignedInt sentinel = 0x19384756u;
		record.xferUnsignedInt(&sentinel);
		record.rewind();
		Upgrade_readRetiredVisualSnapshot(&record);
		sentinel = 0;
		record.xferUnsignedInt(&sentinel);
		CHECK_EQ(sentinel, 0x19384756u);
	}
	for (Int broken = 0; broken < 2; ++broken)
	{
		LegacyUpgradeMemoryXfer record;
		XferVersion version = broken ? 2 : 1;
		record.xferVersion(&version, 2);
		UpgradeStatusType status = (UpgradeStatusType)99;
		record.xferUser(&status, sizeof(status));
		record.rewind();
		Bool refused = FALSE;
		try { Upgrade_readRetiredVisualSnapshot(&record); }
		catch (XferStatus error) { refused = error == XFER_INVALID_VERSION; }
		CHECK(refused);
	}
}

TEST(legacy_upgrade_masks_keep_stock_names_omit_verified_visual_markers_and_refuse_other_missing_names)
{
	CHECK(bootOnce());
	UpgradeCenter *saved = TheUpgradeCenter;
	TheUpgradeCenter = NEW UpgradeCenter;
	const UpgradeTemplate *radar = TheUpgradeCenter->newUpgrade("Upgrade_AmericaRadar");
	const char *missing[] = { "Upgrade_PowerProp_Paladin1", "Upgrade_TurkiyeMptRifles", "Upgrade_MapAuthorMissingUpgrade" };
	for (Int kind = 0; kind < 3; ++kind)
	{
		LegacyUpgradeMemoryXfer record;
		XferVersion version = 1;
		record.xferVersion(&version, 1);
		UnsignedShort count = 2;
		record.xferUnsignedShort(&count);
		AsciiString stock("Upgrade_AmericaRadar"), retired(missing[kind]);
		record.xferAsciiString(&stock);
		record.xferAsciiString(&retired);
		UnsignedInt sentinel = 0x19384756u;
		record.xferUnsignedInt(&sentinel);
		record.rewind();
		UpgradeMaskType loaded;
		Bool refused = FALSE;
		try { record.xferUpgradeMask(&loaded); }
		catch (const UnsupportedUpgradeError &error)
		{
			refused = TRUE;
			CHECK_STR(error.upgradeName.str(), missing[kind]);
		}
		CHECK_EQ(refused, kind != 0);
		if (!refused)
		{
			CHECK(loaded.testForAll(radar->getUpgradeMask()));
			sentinel = 0;
			record.xferUnsignedInt(&sentinel);
			CHECK_EQ(sentinel, 0x19384756u);
		}
		CHECK(TheUpgradeCenter->findUpgrade(retired) == NULL);
	}
	delete TheUpgradeCenter;
	TheUpgradeCenter = saved;
}
