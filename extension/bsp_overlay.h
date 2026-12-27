#ifndef _INCLUDE_BSPPEEK_BSP_OVERLAY_H_
#define _INCLUDE_BSPPEEK_BSP_OVERLAY_H_

#include "bsp_seam.h"

#include <chrono>

// The seam tests at every BSPSeam::WallEdgePoints point, for a set of movement values:
// in steps from the natives, and from Work while the game server hibernates (no game frame runs then).
// Passes are saved per map, extension build, spacing, values and edge points, when finished or at map end;
// a finished one's save drops the map's files of other BSP versions, builds and edge points that went unused for 30 days.
namespace BSPOverlay
{
	enum
	{
		KIND_PIXELSURF = 1,
		KIND_HEADSEAM = 2,
		KIND_TEXTUREBUG = 4,
		KIND_PIXELWALK = 8,
		KIND_PIXELWALK_EXACT = 16,
		KIND_PIXELSURF_WALK_IN = 32,
	};

	// Points nearest origin first (null: in point order). With useCache this map's pass for these values goes on (or is done),
	// else a saved one is loaded; without, it starts over. 1 done, 0 started, -1 no points, -2 points still building (no pass then).
	int Start(const BSPSeam::MoveValues &values, float spacing, const float *origin, bool useCache);
	// The started pass's untested points nearest origin first. Returns the points left, -1 without a pass.
	int Nearest(const float origin[3]);
	// Runs the pass for up to seconds; returns the points left, -1 without a pass.
	int Step(float seconds);
	// The started pass's points, -1 without one.
	int KindCount();
	// Its kinds at a point below KindCount(): KIND_*, -1 untested.
	int KindsAt(int point);
	// Values also tested on this map while the server hibernates, saved for later. Cleared at map end.
	void Queue(const BSPSeam::MoveValues &values, float spacing);

	// The active pass, then the queued values, until the deadline or nothing is left. Run while the server hibernates.
	void Work(std::chrono::steady_clock::time_point until);

	void OnLoad(const char *extensionPath);
	// The map and the cache folder. The cache key is read from the map's BSP on the first save or load.
	void OnMapStart(const char *mapname, const char *cacheDir);
	// Saves unfinished passes. Before BSPLumps::Clear: the cache key needs the lumps.
	void OnMapEnd();
} // namespace BSPOverlay

#endif
