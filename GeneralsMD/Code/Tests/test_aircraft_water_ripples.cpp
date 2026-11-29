#include "GameClient/AircraftWaterRipples.h"
#include "GameClient/AircraftWaterImpact.h"
#include "GameClient/AircraftWaterSurface.h"
#include <cmath>
#include <cstdio>
#include <limits>

static int failures = 0;
static void expect( bool condition, const char *message )
{
	if( !condition ) { std::fprintf(stderr, "FAIL: %s\n", message); ++failures; }
}

static AircraftWaterRipple event( unsigned owner, unsigned kind )
{
	return AircraftWaterRipple{float(owner), 20, 10, 0, 1, 0, 1, 80, kind, {}, owner};
}

static bool contains( const AircraftWaterRipple *ripples, unsigned count, unsigned owner )
{
	for( unsigned i = 0; i < count; ++i ) if( ripples[i].x == float(owner) ) return true;
	return false;
}

static float correlation(const float *a,const float *b,unsigned count)
{
	double sumA=0,sumB=0,sumAA=0,sumBB=0,sumAB=0;
	for(unsigned i=0;i<count;++i) {
		sumA+=a[i];sumB+=b[i];
		sumAA+=double(a[i])*a[i];sumBB+=double(b[i])*b[i];
		sumAB+=double(a[i])*b[i];
	}
	const double variance=(sumAA-sumA*sumA/count)*(sumBB-sumB*sumB/count);
	return variance>0?float((sumAB-sumA*sumB/count)/std::sqrt(variance)):0;
}

static void checkSustainedRotorTrain(float depth,unsigned owner)
{
	using namespace AircraftWaterSurface;
	static Field field;
	field.Reset();
	constexpr unsigned samples=201;
	float signals[3][samples]={};
	float low[3]={MaxDisplacement,MaxDisplacement,MaxDisplacement};
	float high[3]={-MaxDisplacement,-MaxDisplacement,-MaxDisplacement};
	float centerLow=MaxDisplacement,centerHigh=-MaxDisplacement;
	unsigned observed=0,simultaneousCrests=0;
	for(unsigned frame=1;frame<=900;++frame) {
		field.AddSource(owner,64,64,10,58,.386f,frame);
		field.Advance(frame,30,[&](float,float,float) {return depth;});
		if(frame<300 || frame%3) continue;
		const Snapshot &surface=field.Published();
		for(unsigned ring=0;ring<3;++ring) {
			const float h=surface.SampleHeight(64+75+20*ring,64,10);
			signals[ring][observed]=h;
			low[ring]=std::min(low[ring],h);high[ring]=std::max(high[ring],h);
		}
		++observed;
		const float center=surface.SampleHeight(64,64,10);
		centerLow=std::min(centerLow,center);centerHigh=std::max(centerHigh,center);

		// The complete pressure footprint ends at 82.94 units. Count
		// separate positive crests entirely outside it in one snapshot.
		float previous=surface.SampleHeight(64+86,64,10);
		float current=surface.SampleHeight(64+90,64,10);
		float lastCrest=-1000;
		unsigned crests=0;
		for(float radius=94;radius<=178;radius+=4) {
			const float next=surface.SampleHeight(64+radius,64,10);
			if(current>previous && current>=next && current>.05f && radius-4-lastCrest>.7f*58) {
				++crests;lastCrest=radius-4;
			}
			previous=current;current=next;
		}
		simultaneousCrests=std::max(simultaneousCrests,crests);
	}
	expect(observed==samples, "wave-train trace covers twenty sustained seconds after startup");
	if(depth<1) {
		expect(high[0]<.025f && low[0]>-.025f
			&& high[1]<.01f && low[1]>-.01f && high[2]<.005f && low[2]>-.005f
			&& centerLow>-.2f && centerHigh<0,
			"a sub-unit canal remains quiet through sustained rotor pressure cycles");
		return;
	}
	expect(high[0]>.15f && low[0]<-.15f && high[0]<.6f && low[0]>-.6f
		&& high[1]>.1f && low[1]<-.1f && high[1]<.5f && low[1]>-.5f
		&& high[2]>.08f && low[2]<-.08f && high[2]<.4f && low[2]>-.4f,
		"stock rotor repeatedly sends visible signed waves through exposed mid-field water");
	expect(centerLow>-.9f && centerHigh<-.05f,
		"the outgoing pressure train preserves a modest central depression");
	expect(simultaneousCrests>=2,
		"at least two successive crests travel outside the compact pressure footprint at once");

	const float travel=20/std::sqrt(std::min(28.0f*28.0f,40*depth));
	const unsigned firstLag=std::max(1u,unsigned(.6f*travel/.1f));
	const unsigned lastLag=unsigned(std::ceil(1.4f*travel/.1f));
	for(unsigned ring=0;ring<2;++ring) {
		float best=-1;unsigned bestLag=firstLag;
		for(unsigned lag=firstLag;lag<=lastLag;++lag) {
			const float forward=correlation(signals[ring],signals[ring+1]+lag,samples-lag);
			if(forward>best) {best=forward;bestLag=lag;}
		}
		const float reversed=correlation(signals[ring+1],signals[ring]+bestLag,samples-bestLag);
		expect(best>.9f && best>reversed+.5f,
			"radially separated waves arrive later outward at the shallow-water propagation speed");
	}
}

static AircraftWaterSurface::Sample referenceSurface(const AircraftWaterSurface::Snapshot &surface,
	float x,float y,float level)
{
	using namespace AircraftWaterSurface;
	if(!surface.count || !std::isfinite(x) || !std::isfinite(y)) return {};
	const int li=surface.Level(level);
	if(li<0) return {};
	const auto &bound=surface.bounds[li];
	if(x<bound.minX || y<bound.minY || x>bound.maxX || y>bound.maxY) return {};
	const float gx=x/CellSpacing-.5f,gy=y/CellSpacing-.5f;
	const int ix=int(std::floor(gx)),iy=int(std::floor(gy));
	const float fx=gx-ix,fy=gy-iy;
	const Sample a=surface.NodeSurface(ix,iy,unsigned(li));
	const Sample b=surface.NodeSurface(ix+1,iy,unsigned(li));
	const Sample c=surface.NodeSurface(ix,iy+1,unsigned(li));
	const Sample d=surface.NodeSurface(ix+1,iy+1,unsigned(li));
	return {(a.height+(b.height-a.height)*fx)*(1-fy)+(c.height+(d.height-c.height)*fx)*fy,
		std::clamp((a.foam+(b.foam-a.foam)*fx)*(1-fy)+(c.foam+(d.foam-c.foam)*fx)*fy,0.0f,1.0f)};
}

static void checkSurfaceSampling()
{
	using namespace AircraftWaterSurface;
	static Snapshot surface;
	surface.Clear();
	surface.levelCount=2;
	for(unsigned level=0;level<2;++level) {
		surface.bounds[level]={10+10*float(level),-256,-256,256,256};
		for(int ty=-2;ty<=1;++ty) for(int tx=-2;tx<=1;++tx) {
			// Missing opposite corners exercise all combinations of sparse seams.
			if((tx==-1 && ty==0) || (tx==0 && ty==-1)) continue;
			Tile &tile=surface.tiles[surface.count];
			tile.tileX=tx;tile.tileY=ty;
			tile.level=surface.bounds[level].level;tile.levelIndex=level;
			for(unsigned cell=0;cell<TileSamples;++cell) {
				const int gx=tx*int(TileCells)+int(cell%TileCells);
				const int gy=ty*int(TileCells)+int(cell/TileCells);
				tile.heights[cell]=cell%17?.0025f*(5*gx-3*gy)+.07f*level:-0.0f;
				tile.foam[cell]=std::clamp(.35f+.004f*(gx+2*gy)+.1f*level,0.0f,1.0f);
			}
			unsigned hash=Hash(tx,ty,level);
			while(surface.lookup[hash]) hash=(hash+1)&(HashSize-1);
			surface.lookup[hash]=++surface.count;
		}
	}
	const float coordinates[]={-260,-256,-252.001f,-252,-248,-132.01f,-132,-128.01f,-128,-127.99f,
		-124,-4.01f,-4,-.01f,0,.01f,3.99f,4,4.01f,12.5f,68.25f,123.99f,124,124.01f,
		127.99f,128,128.01f,131.99f,132,252,256,260};
	for(float level:{10.0f,20.0f,30.0f}) for(float y:coordinates) for(float x:coordinates) {
		const Sample expected=referenceSurface(surface,x,y,level);
		const Sample actual=surface.SampleSurface(x,y,level);
		expect(actual.height==expected.height && std::signbit(actual.height)==std::signbit(expected.height)
			&& actual.foam==expected.foam && std::signbit(actual.foam)==std::signbit(expected.foam),
			"single-tile sampling exactly preserves seams, missing tiles, negative coordinates and signed results");
		const Sample resolved=surface.SampleSurfaceAtLevel(x,y,surface.Level(level));
		expect(resolved.height==actual.height && std::signbit(resolved.height)==std::signbit(actual.height)
			&& resolved.foam==actual.foam && std::signbit(resolved.foam)==std::signbit(actual.foam),
			"resolved-level sampling preserves valid and missing-level interpolation exactly");
	}
	for(int levelIndex:{-1,2,10000}) {
		const Sample invalid=surface.SampleSurfaceAtLevel(64,64,levelIndex);
		expect(invalid.height==0 && invalid.foam==0, "invalid resolved water levels sample an empty surface");
	}
	for(float invalid:{std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}) {
		const Sample invalidX=surface.SampleSurfaceAtLevel(invalid,64,0);
		const Sample invalidY=surface.SampleSurfaceAtLevel(64,invalid,0);
		const Sample invalidLevel=surface.SampleSurface(64,64,invalid);
		expect(invalidX.height==0 && invalidX.foam==0 && invalidY.height==0 && invalidY.foam==0
			&& invalidLevel.height==0 && invalidLevel.foam==0,
			"resolved sampling rejects nonfinite coordinates and the level wrapper preserves invalid-level behavior");
	}
}

static void foamRange(const AircraftWaterSurface::Snapshot &surface,float x,float y,float radius,
	float &minimum,float &maximum)
{
	minimum=1;maximum=0;
	for(unsigned angle=0;angle<48;++angle) {
		const float phase=6.283185307f*angle/48;
		const float coverage=surface.SampleSurface(x+radius*std::cos(phase),y+radius*std::sin(phase),10).foam;
		minimum=std::min(minimum,coverage);maximum=std::max(maximum,coverage);
	}
}

static void checkRotorFoam()
{
	using namespace AircraftWaterSurface;
	static Field field;
	field.Reset();
	auto carrierWater=[](float,float,float) {return 7.0f;};
	expect(field.Published().SampleSurface(64,64,10).foam==0,
		"untouched physical water has no rotor aeration");
	field.AddSource(11,64,64,10,58,.386f,1);
	expect(field.Published().SampleSurface(64,64,10).foam==0,
		"fresh rotor foam remains unpublished until client sync");
	field.Advance(1,30,carrierWater);
	float low=0,high=0;
	foamRange(field.Published(),64,64,30,low,high);
	expect(high<.01f, "fresh rotor aeration settles in instead of instantly painting a bright patch");
	for(unsigned frame=2;frame<=240;++frame) {
		field.AddSource(11,64,64,10,58,.386f,frame);
		field.Advance(frame,30,carrierWater);
	}
	foamRange(field.Published(),64,64,30,low,high);
	const float settledPeak=high;
	expect(high>.4f && high-low>.25f && field.Published().SampleSurface(64,64,10).foam<.3f,
		"settled rotor aeration has broken strong outer patches and a reduced centre");
	foamRange(field.Published(),64,64,40,low,high);
	expect(high>.2f, "direct downwash foam extends beyond dense airborne spray");
	foamRange(field.Published(),64,64,58,low,high);
	expect(high<.005f, "rotor foam feathers away at the original wash footprint");
	for(float radius:{75.0f,95.0f,120.0f}) {
		foamRange(field.Published(),64,64,radius,low,high);
		expect(high==0, "outer travelling crests remain wholly free of rotor foam");
	}
	expect(field.Published().SampleSurface(94,64,20).foam==0
		&& field.Published().SampleSurface(1000,1000,10).foam==0,
		"rotor foam cannot enter another elevation or untouched water");
	for(unsigned i=0;i<field.Published().count;++i) {
		const Tile &tile=field.Published().tiles[i];
		for(float coverage:tile.foam) {
			expect(std::isfinite(coverage) && coverage>=0 && coverage<=1,
				"published rotor foam remains bounded coverage");
		}
	}
	for(unsigned frame=241;frame<=330;++frame) {
		field.AddSource(11,400,64,10,58,.386f,frame);
		field.Advance(frame,30,carrierWater);
		if(frame==270) {
			foamRange(field.Published(),64,64,30,low,high);
			expect(high>settledPeak*.1f && high<settledPeak*.35f,
				"departing downwash leaves a short settling foam patch at its old world position");
		}
	}
	foamRange(field.Published(),64,64,30,low,high);
	expect(high<settledPeak*.02f,
		"old rotor aeration clears within a few seconds without travelling with the waves");
	foamRange(field.Published(),400,64,30,low,high);
	expect(high>.3f, "a translated rotor builds a separate aerated patch beneath its new position");

	field.Reset();
	for(unsigned frame=1;frame<=240;++frame) {
		field.AddSource(11,64,64,10,58,.386f,frame);
		field.Advance(frame,30,[](float,float,float) {return .75f;});
	}
	float shallowPeak=0;
	for(unsigned i=0;i<field.Published().count;++i)
		for(float coverage:field.Published().tiles[i].foam) shallowPeak=std::max(shallowPeak,coverage);
	expect(shallowPeak<.03f, "sub-unit canals suppress direct rotor aeration as well as surface agitation");

	field.Reset();
	float crossingWave=0;
	for(unsigned frame=1;frame<=240;++frame) {
		field.AddSource(11,0,64,10,32,.386f,frame);
		field.AddSource(12,128,64,10,32,.386f,frame);
		field.Advance(frame,30,carrierWater);
		const Sample crossing=field.Published().SampleSurface(64,64,10);
		crossingWave=std::max(crossingWave,std::fabs(crossing.height));
		expect(crossing.foam==0, "crossing signed waves never create aeration outside direct downwash");
		expect(crossing.height==field.Published().SampleHeight(64,64,10),
			"combined surface sampling preserves the signed height-only contract");
	}
	expect(crossingWave>.01f, "the foam-free crossing control contains real rotor waves");

	field.Reset();
	for(unsigned frame=1;frame<=120;++frame) {
		field.AddSource(11,-24,64,10,58,.386f,frame);
		field.Advance(frame,30,[](float x,float,float) {return x<0?7.0f:0.0f;});
	}
	expect(field.Published().SampleSurface(4,64,10).foam==0
		&& field.Published().SampleSurface(20,64,10).foam==0,
		"a dry bank cannot receive rotor foam even inside the downwash radius");
	field.Reset();
	expect(field.Published().SampleSurface(-24,64,10).foam==0,
		"map reset clears published aeration and its retained cells");
}

static void checkPhysicalWaterAdmission()
{
	using namespace AircraftWaterSurface;
	// The production overload reads the actual WaterHandle/PolygonTrigger
	// interface. These fixtures keep its admission path standalone.
	struct Polygon { bool river; bool isRiver() const { return river; } };
	struct Water { const Polygon *m_polygon; };
	const Polygon lakePolygon={false},riverPolygon={true};
	const Water lake={&lakePolygon},river={&riverPolygon},grid={nullptr};
	static Field field;
	field.Reset();
	unsigned depthQueries=0;
	float farthestProbe=0;
	auto depth=[&](float x,float,float) {
		++depthQueries;farthestProbe=std::max(farthestProbe,std::fabs(x));return 30.0f;
	};
	for(unsigned owner=1;owner<=MaxSources;++owner)
		field.AddSource(owner,64,64,10,58,.6f,1,&river);
	field.AddSource(100,64,64,10,58,.6f,1,&grid);
	field.AddSource(101,64,64,10,58,.6f,1,static_cast<const Water *>(nullptr));
	field.Advance(1,30,depth);
	expect(field.Published().count==0 && field.Published().drivingCount==0 && depthQueries==0,
		"river, grid and missing water cannot allocate physical sources or begin terrain work");
	for(unsigned frame=2;frame<=120;++frame) {
		field.AddSource(200,64,64,10,58,.6f,frame,&lake);
		field.Advance(frame,30,depth);
		if(frame==2) expect(field.Published().IsDriving(200),
			"river owners cannot consume the physical slots needed by the next lake rotor");
	}
	expect(field.Published().IsDriving(200) && field.Published().SampleHeight(64,64,10)<-.05f,
		"ineligible river owners leave capacity available for a planar lake rotor");
	farthestProbe=0;
	field.AddSource(200,3000,64,10,58,.6f,121,&river);
	field.Advance(121,30,depth);
	expect(!field.Published().IsDriving(200) && field.Published().count>0
		&& std::fabs(field.Published().SampleHeight(64,64,10))>.02f && farthestProbe<500,
		"crossing onto a river stops forcing without allocating river tiles or erasing the released lake wake");
	field.AddSource(200,3000,64,10,58,.6f,122,&grid);
	field.Advance(122,30,depth);
	expect(!field.Published().IsDriving(200) && field.Published().count>0,
		"grid water also preserves the independently settling old lake wake");
	field.AddSource(200,3000,64,10,58,.6f,320,&river);
	field.Advance(320,30,depth);
	expect(field.Published().count==0 && !field.Published().IsDriving(200),
		"released lake wakes expire while the rotor remains on analytic river water");
}

int main()
{
	// Crash spray follows the measured path, including lateral flight, with no eastward bias
	// for a vertical impact. The velocity passed to the runtime is units per game second.
	const float headings[][2] = {{175, 0}, {0, 175}, {-175, 0}, {0, -175}, {120, -160}};
	for (const auto &heading : headings)
	{
		const AircraftWaterTravel travel = aircraftWaterTravel(heading[0], heading[1]);
		expect(std::fabs(travel.x*travel.x + travel.y*travel.y - 1.0f) < 0.00001f, "travel heading is normalized");
		expect(travel.x*heading[0] + travel.y*heading[1] > 0, "spray fans along actual travel in every heading");
		const AircraftWaterFlight returned = aircraftWaterFlight(0.75f, travel.x*travel.inheritedSpeed/30,
			travel.y*travel.inheritedSpeed/30, 3.7f, -0.12f, 0.99f, 72);
		expect(returned.frames > 30 && returned.frames < 72, "authored spray visibly rises and returns before expiry");
		expect(returned.x*heading[0] + returned.y*heading[1] > 0, "return foam follows the directional plume");
	}
	const AircraftWaterTravel vertical = aircraftWaterTravel(0, 0);
	expect(vertical.inheritedSpeed == 0, "vertical entry adds no arbitrary directional carry");
	expect(aircraftWaterTravel(10000, -10000).inheritedSpeed == 90, "fast crashes cannot throw an unbounded plume");
	const AircraftWaterFlight exact = aircraftWaterFlight(0, 1, -2, 4, -1, 1, 20);
	expect(exact.frames == 7 && exact.x == 7 && exact.y == -14, "return uses gravity then damping then movement, matching Particle::update");
	const AircraftWaterFlight retail = aircraftWaterFlight(0.75f, 2, 1, 3.7f, -0.12f, 0.99f, 72);
	const AircraftWaterFlight doubled = aircraftWaterFlight(0.75f, 1, 0.5f, 1.85f, -0.03f, std::sqrt(0.99f), 144);
	expect(std::fabs(float(retail.frames)/30 - float(doubled.frames)/60) < 0.05f,
		"return delay tracks game time at either logic rate");
	expect(std::fabs(retail.x-doubled.x) < 2 && std::fabs(retail.y-doubled.y) < 1,
		"converted gravity and damping preserve the contact footprint at either logic rate");
	expect(aircraftWaterFlight(1, 1, 0, 2, 0, 1, 72).frames == 0,
		"a malformed nonfalling template cannot schedule false return foam");
	auto sea = [](float x, float y) { return x > 0 && y > -50 && y < 50; };
	expect(aircraftWaterFoamFootprint(20, 0, 8, sea), "a compact patch entirely in water is admitted");
	expect(!aircraftWaterFoamFootprint(5, 0, 8, sea), "return foam overlapping a bank is rejected");
	expect(!aircraftWaterFoamFootprint(-20, 0, 8, sea), "return foam on dry land is rejected");
	expect(!aircraftWaterFoamFootprint(5, 5, 8, [](float x, float y) { return x+y > 0; }),
		"diagonal banks cannot fall between the foam rim checks");
	expect(!aircraftWaterFoamFootprint(20, 0, aircraftWaterFoamRadius(0.49f, 1), sea),
		"small return sprites retain their unscaled emission footprint at a bank");
	expect(!aircraftWaterFoamFootprint(40, 0, aircraftWaterFoamRadius(1, 2), sea),
		"enlarged global particle sprites require a wider wet footprint");
	expect(aircraftWaterFoamFootprint(35, 0, aircraftWaterFoamRadius(0.49f, 1), sea),
		"small return patches retain their open-water admission");

	AircraftWaterFlight contacts[AircraftWaterReturnCount] = {};
	unsigned earliest = 72, latest = 0;
	float smallest = 1, largest = 0;
	for (unsigned i = 0; i < AircraftWaterReturnCount; ++i)
	{
		const AircraftWaterReturnSample sample = aircraftWaterReturnSample(i);
		expect(sample.along != sample.lateral && sample.along != sample.vertical && sample.lateral != sample.vertical,
			"return velocities use independent local component samples");
		// ReforgedAircraftWaterPlume's retail launch range for a moving Raptor.
		contacts[i] = aircraftWaterFlight(0.75f, -1.10f + 2.20f * sample.along + 70.0f / 30,
			-1.50f + 3.00f * sample.lateral, 1.55f + 2.65f * sample.vertical, -0.12f, 0.99f, 72);
		expect(contacts[i].frames && contacts[i].x > 50 && contacts[i].x < 130 && std::fabs(contacts[i].y) < 35,
			"four return patches stay in a compact forward footprint");
		if (contacts[i].frames < earliest) earliest = contacts[i].frames;
		if (contacts[i].frames > latest) latest = contacts[i].frames;
		if (sample.size < smallest) smallest = sample.size;
		if (sample.size > largest) largest = sample.size;
	}
	const float area = (contacts[1].x-contacts[0].x)*(contacts[2].y-contacts[0].y)
		- (contacts[1].y-contacts[0].y)*(contacts[2].x-contacts[0].x);
	expect(std::fabs(area) > 100, "return foam does not form ruler-straight stamps");
	expect(latest > earliest + 3 && latest-earliest < 20, "return foam arrives in staggered bursts");
	expect(largest-smallest > 0.1f && smallest >= 0.75f && largest <= 0.95f,
		"return foam size varies modestly without unbounded coverage");

	// EXRainDrop is vertical in texture space. Verify the screen-Y sign against the actual
	// PointGroup/GPU +Y quad axis, rather than treating its angle as a world-space heading.
	AircraftWaterStreak east = {}, west = {}, straight = {};
	expect(aircraftWaterStreak(2, -3, 1, 2, 60, 0, &east)
		&& aircraftWaterStreak(-2, -3, -1, 2, 60, 0, &west), "opposite projected travel has a valid rain-streak tangent");
	const float firstAngle = east.angle + east.rate;
	const float lastAngle = east.angle + east.rate * 59;
	expect(std::fabs((-std::sin(firstAngle)*2 - std::cos(firstAngle)*-3)/std::sqrt(13.0f) - 1) < 0.00001f,
		"first CPU/GPU update aligns texture +Y with the projected rising velocity");
	expect(std::fabs((-std::sin(lastAngle)*1 - std::cos(lastAngle)*2)/std::sqrt(5.0f) - 1) < 0.00001f,
		"last visible update aligns the streak with its projected falling velocity");
	expect(east.rate < 0 && west.rate > 0 && std::fabs(east.rate+west.rate) < 0.00001f,
		"opposite travel turns rain streaks in opposite screen directions");
	expect(aircraftWaterStreak(0, -2, 0, 3, 60, 0.05f, &straight) && straight.rate == 0
		&& std::fabs(straight.angle-0.05f) < 0.00001f, "vertical return keeps a vertical streak with small INI jitter");
	expect(!aircraftWaterStreak(0, 0, 0, 0, 60, 0, &straight), "zero projected motion preserves the authored fallback");
	expect(aircraftWaterStreak(0, 0, 1, 2, 60, 0, &straight) && straight.rate == 0,
		"an initially degenerate projection uses its valid descending tangent without spinning");
	float terminalX = 2, terminalY = -1, terminalZ = 3.7f;
	aircraftWaterTerminalVelocity(&terminalX, &terminalY, &terminalZ, -0.12f, 0.99f, 56);
	float referenceX = 2, referenceY = -1, referenceZ = 3.7f;
	for (unsigned frame = 0; frame < 56; ++frame)
	{ referenceX *= 0.99f; referenceY *= 0.99f; referenceZ = (referenceZ-0.12f)*0.99f; }
	expect(std::fabs(terminalX-referenceX) < 0.00001f && std::fabs(terminalY-referenceY) < 0.00001f
		&& std::fabs(terminalZ-referenceZ) < 0.0001f, "birth-only terminal tangent matches bounded ballistic integration");

	const float rotorRadius = 70.0f, washHeight = 140.0f;
	float settled = 0.0f;
	for( unsigned frame = 0; frame < 30; ++frame )
		settled = aircraftWaterHoverAmount(settled, 0.0f, rotorRadius, 1.0f / 30.0f);
	expect(std::fabs(settled - 0.65f) < 0.00001f, "stationary rotors build a surface wave in game seconds");
	expect(std::fabs(settled - aircraftWaterHoverAmount(0, 0, rotorRadius, 1.0f)) < 0.00001f,
		"catch-up ticks build waves at the same rate");
	settled = aircraftWaterHoverAmount(settled, 0, rotorRadius, 2.0f);
	expect(settled == 1.0f && aircraftWaterHoverAmount(settled, 3.0f, rotorRadius, 0.1f) == 1.0f,
		"a sustained hover or slight drift keeps driving the same patch");
	const float slow = aircraftWaterHoverAmount(settled, 0.25f * rotorRadius, rotorRadius, 0.1f);
	expect(slow > 0 && slow < settled, "the outer waves blend out as a helicopter accelerates");
	const float moving = aircraftWaterHoverAmount(settled, 100.0f, rotorRadius, 0.1f);
	const AircraftWaterHover flight = aircraftWaterHover(moving, rotorRadius, 100.0f, washHeight);
	expect(flight.extraRadius == 0 && flight.strength == 0, "forward flight keeps its original footprint and strength");
	const AircraftWaterHover low = aircraftWaterHover(settled, rotorRadius, 20, washHeight);
	const AircraftWaterHover cruise = aircraftWaterHover(settled, rotorRadius, 100, washHeight);
	const AircraftWaterHover high = aircraftWaterHover(settled, rotorRadius, 139, washHeight);
	const AircraftWaterHover cutoff = aircraftWaterHover(settled, rotorRadius, washHeight, washHeight);
	expect(low.strength > cruise.strength && cruise.strength > high.strength && high.strength > 0,
		"stationary downwash weakens with height");
	expect(low.extraRadius > 0 && cruise.extraRadius > low.extraRadius && high.extraRadius < cruise.extraRadius
		&& cutoff.extraRadius == 0 && cutoff.strength == 0, "the footprint spreads with height and tapers at the wash limit");

	AircraftWaterRippleBuffer buffer;
	AircraftWaterRipple out[AircraftWaterRippleBuffer::Capacity + 1] = {};
	expect(buffer.copy(out, AircraftWaterRippleBuffer::Capacity) == 0, "new buffer is empty");
	expect(buffer.add(1, event(1, AircraftWaterRotor), 30, 30), "rotor source is accepted");
	expect(buffer.copy(out, 16) == 0, "producer writes stay unpublished until client sync");
	buffer.publish(30, 30);
	expect(buffer.copy(out, 16) == 1 && out[0].age == 0, "sync publishes the new source");
	buffer.add(1, event(2, AircraftWaterRotor), 31, 30);
	expect(buffer.copy(out, 16) == 1 && out[0].x == 1, "refresh cannot modify the render snapshot");
	buffer.publish(31, 30);
	expect(buffer.copy(out, 16) == 1 && out[0].x == 2, "a source refresh replaces its previous position");
	buffer.clearSource(1);
	expect(buffer.copy(out, 16) == 1, "removal also waits for publication");
	buffer.publish(31, 30);
	expect(buffer.copy(out, 16) == 0, "hidden or departed sources disappear at sync");

	buffer.reset();
	AircraftWaterRipple hover = event(1, AircraftWaterRotor);
	hover.hover = cruise;
	buffer.add(1, hover, 30, 30);
	buffer.add(2, event(2, AircraftWaterImpact), 30, 30);
	buffer.publish(35, 30);
	expect(buffer.copy(out, 16) == 2 && std::fabs(out[0].age - 1.0f/6.0f) < 0.00001f,
		"age uses logic seconds");
	expect(out[0].strength > 0 && out[0].strength < 1 && out[1].strength == 1,
		"repeating sources fade while impacts keep shader-controlled strength");
	expect(std::fabs(out[0].hover.strength - cruise.strength * out[0].strength) < 0.00001f
		&& out[0].hover.extraRadius == cruise.extraRadius && out[1].hover.strength == 0,
		"an unrefreshed rotor's outer waves fade on the existing source without affecting an impact");
	buffer.clearSource(2);
	buffer.publish(41, 30);
	expect(buffer.copy(out, 16) == 1 && out[0].kind == AircraftWaterImpact, "source expiry and removal preserve independent impact rings");
	buffer.publish(149, 30);
	expect(buffer.copy(out, 16) == 1, "impact lasts until four logic seconds");
	buffer.publish(150, 30);
	expect(buffer.copy(out, 16) == 0, "impact expires at four logic seconds");

	buffer.reset();
	// An older jet must go before a newer rotor under pressure.
	buffer.add(1, event(1, AircraftWaterJet), 30, 30);
	for( unsigned i = 2; i <= 16; ++i ) buffer.add(i, event(i, AircraftWaterRotor), 31, 30);
	buffer.add(17, event(17, AircraftWaterRotor), 32, 30);
	buffer.publish(32, 30);
	unsigned count = buffer.copy(out, 16);
	expect(count == 16 && !contains(out, count, 1) && contains(out, count, 2) && contains(out, count, 17),
		"overload evicts the oldest repeating source regardless of aircraft kind");
	// A new crash chooses a repeating source even when an existing crash is older.
	buffer.reset();
	buffer.add(1, event(1, AircraftWaterImpact), 30, 30);
	for( unsigned i = 2; i <= 16; ++i ) buffer.add(i, event(i, AircraftWaterJet), 31, 30);
	buffer.add(17, event(17, AircraftWaterImpact), 32, 30);
	buffer.publish(32, 30);
	count = buffer.copy(out, 16);
	expect(count == 16 && contains(out, count, 1) && contains(out, count, 17) && !contains(out, count, 2),
		"crashes displace the oldest repeating source before another crash");
	buffer.reset();
	for( unsigned i = 1; i <= 16; ++i ) buffer.add(i, event(i, AircraftWaterImpact), 30 + i, 30);
	expect(!buffer.add(17, event(17, AircraftWaterRotor), 47, 30), "live impacts cannot be displaced by repeating sources");
	buffer.add(18, event(18, AircraftWaterImpact), 47, 30);
	buffer.publish(47, 30);
	count = buffer.copy(out, 16);
	expect(count == 16 && !contains(out, count, 1) && contains(out, count, 18), "impact overload replaces its oldest impact");
	out[3].x = -123;
	expect(buffer.copy(out, 3) == 3 && out[3].x == -123 && buffer.copy(nullptr, 16) == 0 && buffer.copy(out, 0) == 0,
		"copy honors null, zero and smaller destination capacities");
	buffer.publish(0, 30);
	expect(buffer.copy(out, 16) == 0, "frame rewind clears the previous match snapshot and sources");
	buffer.add(20, event(20, AircraftWaterImpact), 1, 30);
	buffer.publish(1, 30);
	buffer.add(21, event(21, AircraftWaterImpact), 0, 30);
	expect(buffer.copy(out, 16) == 0, "a deferred producer arriving after rewind clears stale publication");
	buffer.publish(0, 30);
	expect(buffer.copy(out, 16) == 1 && out[0].x == 21, "the first new-match impact survives publication");
	buffer.reset();
	expect(buffer.copy(out, 16) == 0, "reset immediately removes the render snapshot");
	buffer.publish(1, 30);
	expect(buffer.copy(out, 16) == 0, "reset also removes producer slots");

	// Physical rotor waves live on fixed wet world cells, independently of the
	// short-lived optical source packets and aircraft presentation ownership.
	using namespace AircraftWaterSurface;
	static Field physical;
	unsigned depthQueries=0;
	auto deepWater=[&](float,float,float) {++depthQueries;return 30.0f;};
	physical.Advance(1,30,deepWater);
	expect(physical.Published().count==0 && depthQueries==0, "idle physical water allocates and samples no terrain");
	for(unsigned frame=2;frame<=92;++frame) {
		physical.AddSource(7,64,64,10,70,.7f,frame);
		physical.Advance(frame,30,deepWater);
	}
	const Snapshot &wet=physical.Published();
	float minX=0,minY=0,maxX=0,maxY=0;
	expect(wet.IsDriving(7) && wet.HasBounds(10,minX,minY,maxX,maxY) && minX<64 && maxX>64,
		"published admission and world bounds identify the physical emitting rotor");
	expect(wet.SampleHeight(64,64,10)<-.05f, "a hovering rotor produces a broad signed surface depression");
	expect(wet.SampleHeight(64,64,20)==0 && !wet.HasBounds(20,minX,minY,maxX,maxY),
		"another water elevation cannot receive this field");
	const unsigned warmQueries=depthQueries;
	physical.AddSource(7,64,64,10,70,.7f,93);physical.Advance(93,30,deepWater);
	expect(depthQueries==warmQueries, "established pressure cells reuse cached terrain depths");
	physical.AddSource(7,400,64,10,70,.7f,94);physical.Advance(94,30,deepWater);
	expect(std::fabs(physical.Published().SampleHeight(64,64,10))>.03f,
		"a translating rotor leaves signed water motion at its previous world position");
	physical.StopSource(7);physical.Advance(95,30,deepWater);
	expect(!physical.Published().IsDriving(7) && physical.Published().count>0
		&& std::fabs(physical.Published().SampleHeight(64,64,10))>.02f,
		"stopping source forcing preserves its released surface wake");
	physical.Advance(300,30,deepWater);
	expect(physical.Published().count==0, "released wakes have a finite bounded lifetime even after a long frame gap");
	physical.AddSource(8,-64,-64,10,70,.7f,301);physical.Advance(301,30,deepWater);
	physical.Advance(0,30,deepWater);
	expect(physical.Published().count==0, "frame rewind removes old physical waves and source ownership");

	physical.Reset();
	auto dividedWater=[](float x,float,float) {return x<0 || x>32?30.0f:0.0f;};
	for(unsigned frame=1;frame<=120;++frame) {
		physical.AddSource(2,-48,64,10,58,.6f,frame);
		physical.Advance(frame,30,dividedWater);
	}
	expect(physical.Published().SampleHeight(16,64,10)==0
		&& physical.Published().SampleHeight(64,64,10)==0,
		"a dry bank blocks wave flux instead of painting disturbance into another water body");
	physical.Reset();depthQueries=0;
	bool shoreOpened=false;
	auto shoreline=[&](float x,float,float) {++depthQueries;return shoreOpened || x<128?30.0f:0.0f;};
	for(unsigned frame=1;frame<=4;++frame) {
		physical.AddSource(2,64,64,10,58,.6f,frame);
		physical.Advance(frame,30,shoreline);
	}
	const unsigned settledShoreQueries=depthQueries;
	const unsigned settledShoreTiles=physical.Published().count;
	for(unsigned frame=5;frame<=30;++frame) {
		physical.AddSource(2,64,64,10,58,.6f,frame);
		physical.Advance(frame,30,shoreline);
	}
	expect(depthQueries==settledShoreQueries,
		"a stationary shoreline rotor caches fully dry neighbours instead of rescanning them every tick");
	shoreOpened=true;
	physical.AddSource(2,64,64,10,58,.6f,64);
	physical.Advance(64,30,shoreline);
	expect(depthQueries>settledShoreQueries && depthQueries-settledShoreQueries<=8*TileSamples
		&& physical.Published().count>settledShoreTiles,
		"negative shoreline admissions recheck changed terrain on a bounded interval");
	physical.Reset();depthQueries=0;
	physical.AddSource(2,192,64,10,58,.6f,1);physical.Advance(1,30,shoreline);
	expect(depthQueries>0 && physical.Published().IsDriving(2),
		"map reset invalidates negative shoreline terrain admissions");

	physical.Reset();
	auto returnWater=[](float,float,float) {return 30.0f;};
	for(unsigned frame=1;frame<=30;++frame) {
		physical.AddSource(2,64,64,10,70,.8f,frame);
		physical.Advance(frame,30,returnWater);
	}
	for(unsigned frame=31;frame<=180;++frame) physical.Advance(frame,30,returnWater);
	static Field returningRotor;
	returningRotor=physical;
	physical.Advance(181,30,returnWater);
	returningRotor.AddSource(2,64,64,10,70,.8f,181);
	returningRotor.Advance(181,30,returnWater);
	float reentryDifference=0;
	for(unsigned i=0;i<physical.Published().count;++i) {
		const Tile &tile=physical.Published().tiles[i];
		for(unsigned j=0;j<TileSamples;++j) {
			const float x=tile.tileX*TileWidth+(j%TileCells+.5f)*CellSpacing;
			const float y=tile.tileY*TileWidth+(j/TileCells+.5f)*CellSpacing;
			reentryDifference=std::max(reentryDifference,
				std::fabs(tile.heights[j]-returningRotor.Published().SampleHeight(x,y,tile.level)));
		}
		expect(tile.peakCell<TileSamples && tile.peakMagnitude==std::fabs(tile.heights[tile.peakCell]),
			"published tiles expose the absolute peak magnitude and its cell without rescanning vertices");
	}
	expect(reentryDifference<.001f,
		"a rotor returning to a five-second-old wake cannot resurrect its hidden unfaded state");

	// Linear signed superposition is the physical interference contract. Compare
	// the shared two-source solve against independently evolved source fields.
	static Field firstRotor, secondRotor, crossingRotors;
	auto openWater=[](float,float,float) {return 30.0f;};
	for(unsigned frame=1;frame<=90;++frame) {
		firstRotor.AddSource(11,48,64,10,70,.08f,frame);
		secondRotor.AddSource(12,80,64,10,70,.08f,frame);
		crossingRotors.AddSource(11,48,64,10,70,.08f,frame);
		crossingRotors.AddSource(12,80,64,10,70,.08f,frame);
		firstRotor.Advance(frame,30,openWater);secondRotor.Advance(frame,30,openWater);
		crossingRotors.Advance(frame,30,openWater);
	}
	for(float x:{32.0f,64.0f,96.0f}) {
		const float separate=firstRotor.Published().SampleHeight(x,64,10)+secondRotor.Published().SampleHeight(x,64,10);
		expect(std::fabs(crossingRotors.Published().SampleHeight(x,64,10)-separate)<.001f,
			"crossing rotor responses preserve signed constructive and destructive interference");
	}
	// Different depths and source phases exercise the same travelling-wave
	// contract; no assertion depends on a single chosen animation instant.
	checkSustainedRotorTrain(30,11);
	checkSustainedRotorTrain(10,2);
	checkSustainedRotorTrain(7,217);
	checkSustainedRotorTrain(5,11);
	checkSustainedRotorTrain(.75f,11);
	checkRotorFoam();
	checkSurfaceSampling();
	checkPhysicalWaterAdmission();

	physical.Reset();depthQueries=0;
	for(unsigned owner=1;owner<=MaxSources;++owner)
		physical.AddSource(owner,owner*1000.0f,0,10,70,.5f,1);
	physical.Advance(1,30,deepWater);
	expect(physical.Published().count<=MaxTiles && depthQueries<=8*TileSamples,
		"source overload has a fixed per-frame terrain admission budget");

	for(unsigned frame=2;frame<=12;++frame) {
		const unsigned previousQueries=depthQueries;
		for(unsigned owner=1;owner<=MaxSources;++owner)
			physical.AddSource(owner,owner*1000.0f,0,10,70,.5f,frame);
		physical.Advance(frame,30,deepWater);
		expect(depthQueries-previousQueries<=TerrainTilesPerFrame*TileSamples,
			"separated rotor admission preserves its shared terrain sampling budget");
	}
	expect(physical.Published().count==MaxTiles && physical.Published().drivingCount==MaxSources,
		"sixteen distant sustained rotors all receive physical support within the 64-tile budget");
	for(unsigned owner=1;owner<=MaxSources;++owner)
		expect(physical.Published().IsDriving(owner), "earlier rotors cannot permanently starve later owners");
	for(unsigned owner=1;owner<=MaxSources;++owner)
		physical.AddSource(owner,owner==1?20000.0f:owner*1000.0f,0,10,70,.5f,13);
	physical.Advance(13,30,deepWater);
	expect(physical.Published().count==MaxTiles && physical.Published().drivingCount==MaxSources
		&& physical.Published().Find(int(std::floor(20000/TileWidth)),0,0)>=0,
		"a rotor moving into new water reclaims peripheral support without losing any active source centre");

	unsigned periodicQueries=0;
	for(unsigned frame=14;frame<=150;++frame) {
		const unsigned previousQueries=depthQueries;
		for(unsigned owner=1;owner<=MaxSources;++owner)
			physical.AddSource(owner,owner==1?20000.0f:owner*1000.0f,0,10,70,.5f,frame);
		physical.Advance(frame,30,deepWater);
		periodicQueries+=depthQueries-previousQueries;
		expect(depthQueries-previousQueries<=TileSamples,
			"a mature full field spreads wet terrain refresh across frames without periodic scan bursts");
	}
	expect(periodicQueries>=MaxTiles*TileSamples,
		"the bounded refresh cursor revisits every wet tile in a mature field");

	physical.Reset();depthQueries=0;
	bool drained=false,bankMoved=false;
	auto changingWater=[&](float x,float,float) {
		++depthQueries;
		return drained || (bankMoved && x>=64)?0.0f:30.0f;
	};
	for(unsigned frame=1;frame<=280;++frame) {
		if(frame==121) bankMoved=true;
		if(frame==201) drained=true;
		const unsigned previousQueries=depthQueries;
		physical.AddSource(2,64,64,10,58,.6f,frame);
		physical.Advance(frame,30,changingWater);
		expect(depthQueries-previousQueries<=TerrainTilesPerFrame*TileSamples,
			"wet depth refresh and new admissions share one bounded terrain sampling budget");
		if(frame==120)
			expect(physical.Published().SampleSurface(100,64,10).foam>.05f,
				"the changing shoreline control starts with visibly aerated wet water");
		if(frame==200) {
			const Sample dry=physical.Published().SampleSurface(100,64,10);
			expect(physical.Published().count>0 && dry.height==0 && dry.foam==0
				&& !physical.Published().IsDriving(2),
				"cached wet tiles clear height and aeration when a bank moves through their cells");
		}
	}
	expect(physical.Published().count==0 && !physical.Published().IsDriving(2),
		"draining cached water removes its physical tiles and published source ownership");

	physical.Reset();
	auto shallowWater=[](float,float,float) {return .5f;};
	for(unsigned frame=1;frame<=120;++frame) {
		physical.AddSource(2,64,64,10,58,1,frame);physical.Advance(frame,30,shallowWater);
	}
	for(unsigned i=0;i<physical.Published().count;++i) for(float h:physical.Published().tiles[i].heights)
		expect(std::isfinite(h) && h>=-.22501f && h<=MaxDisplacement,
			"authored shallow wet floors retain a finite safe displacement envelope");
	physical.Reset();
	expect(physical.Published().count==0 && !physical.Published().IsDriving(2), "map reset clears the physical render snapshot");

	if( !failures ) std::puts("aircraft water ripples: all checks passed");
	return failures ? 1 : 0;
}
