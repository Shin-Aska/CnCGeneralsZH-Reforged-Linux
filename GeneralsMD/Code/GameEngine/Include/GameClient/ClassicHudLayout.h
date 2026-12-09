// Additional terms under GNU GPL section 7 apply: see LICENSE.md.
#pragma once

#include "Common/OptionsCatalog.h"
#include "GameClient/Display.h"

// The stock art and windows share a fitted 800x600 viewport. Split mode moves its three
// panels horizontally between the edges of the HUD area at that same scale.
struct ClassicHudLayout
{
	enum Panel { RADAR, COMMANDS, SELECTION, PANEL_COUNT };
	enum { DESIGN_WIDTH = 800, DESIGN_HEIGHT = 600, RADAR_SEAM = 182, SELECTION_SEAM = 614 };
	enum { JOIN_OUTSET = 7, RIM_OUTSET = 4, MIN_PANEL_GAP = 26 };

	UIRect viewport;
	IRegion2D area;

	ClassicHudLayout( Int width, Int height, Int placement, Int hudWidth )
		: viewport( UIRectForScreen( width, height ) ),
		  area( placement == HUD_PLACEMENT_SPLIT ? HudAreaForScreen( width, height, hudWidth )
			: IRegion2D{ { viewport.x, viewport.y }, { viewport.x + viewport.w, viewport.y + viewport.h } } )
	{
	}

	Bool isSplit() const
	{
		const Int roomPerGap = scaleX( RIM_OUTSET + 2 * JOIN_OUTSET + MIN_PANEL_GAP );
		return area.width() - viewport.w >= MAX( 2, 2 * roomPerGap );
	}
	Int scaleX( Int x ) const { return x * viewport.w / DESIGN_WIDTH; }
	Int scaleY( Int y ) const { return y * viewport.h / DESIGN_HEIGHT; }

	Panel panelForX( Real x ) const
	{
		const Real center = ( x - viewport.x ) * DESIGN_WIDTH / viewport.w;
		if( center < RADAR_SEAM )
			return RADAR;
		return center >= SELECTION_SEAM ? SELECTION : COMMANDS;
	}

	Int shift( Int panel ) const
	{
		if( !isSplit() )
			return 0;
		const Int rim = scaleX( RIM_OUTSET );
		if( panel == RADAR )
			return area.lo.x + rim - viewport.x;
		return panel == SELECTION ? area.hi.x - rim - viewport.x - viewport.w : 0;
	}

	IRegion2D panelAtRest( Int panel ) const
	{
		const Int edges[] = { 0, scaleX( RADAR_SEAM ), scaleX( SELECTION_SEAM ), viewport.w };
		const Int x = viewport.x + shift( panel );
		const Int y = viewport.y;
		return { { x + edges[panel], y }, { x + edges[panel + 1], y + viewport.h } };
	}

	IRegion2D frameAtRest( Int panel ) const
	{
		IRegion2D rect = panelAtRest( panel );
		if( isSplit() )
		{
			rect.lo.x -= scaleX( panel == RADAR ? RIM_OUTSET : JOIN_OUTSET );
			rect.hi.x += scaleX( panel == SELECTION ? RIM_OUTSET : JOIN_OUTSET );
		}
		return rect;
	}
};

ClassicHudLayout ClassicHudLayoutForDisplay();
