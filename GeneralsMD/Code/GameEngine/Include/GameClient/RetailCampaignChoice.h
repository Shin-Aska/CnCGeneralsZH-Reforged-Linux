#pragma once

// The retail side menu chooses a campaign before opening its stock difficulty panel.
// Keep the pending modal separate from a choice being dispatched back to that side.
class RetailCampaignChoice
{
public:
	RetailCampaignChoice() { cancel(); }
	static const char *campaignName(int side, bool original)
	{
		static const char *const zeroHour[] = { "USA", "GLA", "China" };
		static const char *const generals[] = { "GEN_USA", "GEN_GLA", "GEN_CHINA" };
		return side >= 0 && side < 3 ? (original ? generals[side] : zeroHour[side]) : 0;
	}
	bool begin(int side, bool originalInstalled)
	{
		cancel();
		if (!campaignName(side, false) || !originalInstalled) return false;
		m_pendingSide = side;
		return true;
	}
	bool select(bool original, bool originalInstalled)
	{
		if (m_pendingSide < 0 || (original && !originalInstalled)) return false;
		m_selectedSide = m_pendingSide;
		m_original = original;
		m_pendingSide = -1;
		return true;
	}
	const char *consume(int side)
	{
		if (side < 0 || side != m_selectedSide) return 0;
		const char *name = campaignName(side, m_original);
		cancel();
		return name;
	}
	void cancel() { m_pendingSide = m_selectedSide = -1; m_original = false; }
	int pendingSide() const { return m_pendingSide; }
	int selectedSide() const { return m_selectedSide; }
private:
	int m_pendingSide, m_selectedSide;
	bool m_original;
};
