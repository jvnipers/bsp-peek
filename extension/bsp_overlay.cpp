#include "bsp_overlay.h"
#include "bsp_lumps.h"
#include "bsp_seam.h"
#include "bsp_util.h"
#include "sm_host.h"

#include "tier1/checksum_crc.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <list>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace BSPOverlay
{
	namespace
	{
		constexpr float kSlide = 16.0f; // half a hull: how far a point is tested toward its neighbour at a side wall
		// A pixelsurf also holds a walk-in, a pixelwalk an exact one: passes keep both bits, KindsAt gives the stronger.
		int Covered(int kinds)
		{
			return kinds | (kinds & KIND_PIXELSURF ? KIND_PIXELSURF_WALK_IN : 0) | (kinds & KIND_PIXELWALK ? KIND_PIXELWALK_EXACT : 0);
		}

		int Strongest(int kinds)
		{
			return kinds & ~(kinds & KIND_PIXELSURF ? KIND_PIXELSURF_WALK_IN : 0) & ~(kinds & KIND_PIXELWALK ? KIND_PIXELWALK_EXACT : 0);
		}

		constexpr uint32_t kFormat = 1;
		constexpr int kAllKinds = KIND_PIXELSURF | KIND_HEADSEAM | KIND_TEXTUREBUG | KIND_PIXELWALK | KIND_PIXELWALK_EXACT | KIND_PIXELSURF_WALK_IN;

		using BSPSeam::EdgePoint;
		using BSPSeam::MoveValues;
		using Points = BSPSeam::EdgePoints;

		// The kinds of mask caught at a point moved shift units along its edge.
		// Pixelsurf needs the wall to go on past the edge, something holding a hull over it against the wall, or the wall rising into it as a ramp;
		// head seam and texturebug come from bottom edges and from top edges a face goes on flush above (a seam the lower face's edge stands for).
		struct PointTest
		{
			int kinds = 0;

			void Start(const EdgePoint &at, float shift, int kindMask, const MoveValues &moveValues)
			{
				point = &at;
				mask = kindMask;
				values = &moveValues;
				kinds = 0;
				stage = PIXELWALK;
				search.reset();
				wall[0] = at.pos[0] - at.normal[1] * shift;
				wall[1] = at.pos[1] + at.normal[0] * shift;
				wall[2] = at.pos[2];
				flat[0] = at.normal[0];
				flat[1] = at.normal[1];
				flat[2] = 0.0f;
			}

			// False once done.
			bool Step()
			{
				int bits = point->Bits();
				switch (stage)
				{
					case PIXELWALK:
						// A covered top edge's end: only the exact-position pixelwalk; its stretch runs 1u along the edge from it.
						if (bits & BSPSeam::EDGE_END)
						{
							const float along[2] = {point->c[0] - point->a[0], point->c[1] - point->a[1]};
							float info[4];
							if ((mask & KIND_PIXELWALK_EXACT) && BSPSeam::PixelwalkEnd(wall, flat, along, wall[2], info) > 0)
							{
								kinds |= KIND_PIXELWALK_EXACT;
							}
							return false;
						}
						stage = PIXELSURF;
						if ((mask & (KIND_PIXELWALK | KIND_PIXELWALK_EXACT)) && (bits & (BSPSeam::EDGE_TOP | BSPSeam::EDGE_ROW)))
						{
							float pw[4];
							int f = BSPSeam::PixelwalkCatch(wall, flat, wall[2], pw);
							if (f > 0)
							{
								kinds |= (f & BSPSeam::CATCH_EXACT) ? KIND_PIXELWALK_EXACT : KIND_PIXELWALK;
							}
						}
						return true;
					case PIXELSURF:
						if (!(mask & (KIND_PIXELSURF | KIND_PIXELSURF_WALK_IN))
							|| !(bits & (BSPSeam::EDGE_CONTINUES | BSPSeam::EDGE_RESUMES | BSPSeam::EDGE_RAMP)))
						{
							stage = HEADSEAM;
						}
						else if (int f; !Searching(false, f))
						{
							kinds |= f <= 0 ? 0 : (f & BSPSeam::CATCH_WALK_IN) ? KIND_PIXELSURF_WALK_IN : KIND_PIXELSURF;
							stage = HEADSEAM;
						}
						return true;
					case HEADSEAM:
						if ((bits & BSPSeam::EDGE_TOP) && !(bits & BSPSeam::EDGE_CONTINUES))
						{
							break;
						}
						if (!(mask & KIND_HEADSEAM))
						{
							stage = TEXTUREBUG;
						}
						else if (int f; !Searching(true, f))
						{
							kinds |= f > 0 ? KIND_HEADSEAM : 0;
							stage = TEXTUREBUG;
						}
						return true;
					case TEXTUREBUG:
					{
						float info[2];
						if ((mask & KIND_TEXTUREBUG) && BSPSeam::TexturebugCatch(wall, flat, wall[2], *values, info) > 0)
						{
							kinds |= KIND_TEXTUREBUG;
						}
						break;
					}
				}
				kinds = Covered(kinds) & mask;
				return false;
			}

		private:
			enum
			{
				PIXELWALK,
				PIXELSURF,
				HEADSEAM,
				TEXTUREBUG,
			};

			bool Searching(bool head, int &result)
			{
				if (!search)
				{
					search = std::make_unique<BSPSeam::CatchSearch>(wall, flat, wall[2], *values, head);
				}
				if (search->Step() && !search->Caught())
				{
					return true;
				}
				float speed[2], start[6];
				result = search->Result(speed, start);
				search.reset();
				return false;
			}

			const EdgePoint *point = nullptr;
			const MoveValues *values = nullptr;
			float wall[3], flat[3];
			int mask = 0, stage = PIXELWALK;
			std::unique_ptr<BSPSeam::CatchSearch> search;
		};

		// Point miss to be tested moved toward point other, for the kinds caught there.
		struct Slide
		{
			int miss, other, kinds;
		};

		struct Current
		{
			int point = -1;  // -1 none
			bool own = true; // its own test, else a slide's
			PointTest test;
			std::vector<Slide> slides;
			std::vector<std::pair<int, int>> gained; // point, kinds slides gave: SaveUnfinished takes them back
			int miss = 0, wanted = 0, got = 0;       // the running slide's
			float dir = 0.0f, slide = 0.0f;
		};

		struct Pass
		{
			MoveValues values;
			float spacing;
			const Points *points;                     // BSPSeam's
			std::vector<int> kinds;                   // -1 untested
			std::vector<std::pair<float, int>> order; // a heap of squared distance, point: sorting a big map's takes 20 ms
			Current current;
			bool saved = false;

			bool Done() const
			{
				return Left() == 0;
			}

			int Left() const
			{
				return (int)order.size() + (current.point >= 0);
			}
		};

		struct QueueEntry
		{
			MoveValues values;
			float spacing;
			bool done; // on this map: loaded or finished
		};

		bool g_mapReady = false;
		// g_map: the name in file names (no slashes).
		std::string g_mapName, g_map, g_cacheDir;
		uint32_t g_bspKey = 0, g_buildKey = 0;
		// The map's key, worked out on the first save or load: it reads the BSP file, which a map no plugin tests needn't.
		bool g_keyTried = false, g_cacheOk = false;
		// Each warning once per process: they'd repeat every map.
		bool g_warnedSave = false, g_warnedKey = false;

		// This map's passes per (values, spacing); g_active is the one the natives step and read.
		std::list<Pass> g_passes;
		Pass *g_active = nullptr;
		std::vector<QueueEntry> g_queue;

		struct Crc
		{
			CRC32_t c;

			Crc()
			{
				CRC32_Init(&c);
			}

			void Add(const void *p, size_t n)
			{
				CRC32_ProcessBuffer(&c, p, (int)n);
			}

			uint32_t Done()
			{
				CRC32_t r = c;
				CRC32_Final(&r);
				return (uint32_t)r;
			}
		};

		Pass *FindPass(const MoveValues &values, float spacing)
		{
			for (Pass &p : g_passes)
			{
				if (p.spacing == spacing && p.values == values)
				{
					return &p;
				}
			}
			return nullptr;
		}

		// fn(j) for each point of the same edge's next stretch from point i in direction step (a stretch has a point per height it's tested at).
		// An edge's end point stands alone.
		template<typename F>
		void ForNextStretch(const Points &pts, int i, int step, F &&fn)
		{
			const EdgePoint &from = pts.At(i);
			if (from.Bits() & BSPSeam::EDGE_END)
			{
				return;
			}
			auto onEdge = [&](int j) { return j >= 0 && j < pts.Count() && pts.At(j).edge == from.edge && !(pts.At(j).Bits() & BSPSeam::EDGE_END); };
			auto sameStretch = [&](int j, const EdgePoint &p)
			{
				const EdgePoint &q = pts.At(j);
				return std::equal(p.a, p.a + 2, q.a) && std::equal(p.c, p.c + 2, q.c);
			};
			int j = i + step;
			while (onEdge(j) && sameStretch(j, from))
			{
				j += step;
			}
			if (onEdge(j))
			{
				for (const EdgePoint &next = pts.At(j); onEdge(j) && sameStretch(j, next); j += step)
				{
					fn(j);
				}
			}
		}

		// Slides for the tested points beside i that miss any of kinds.
		void SlideNeighbours(Pass &p, int i, int kinds)
		{
			for (int step : {-1, 1})
			{
				ForNextStretch(*p.points, i, step,
							   [&](int j)
							   {
								   if (p.kinds[j] >= 0 && (kinds & ~p.kinds[j]))
								   {
									   p.current.slides.push_back({j, i, kinds});
								   }
							   });
			}
		}

		// Where the face goes on behind a side wall, a hull against a point can be inside that wall and miss what its neighbour catches.
		// Moved up to kSlide toward the neighbour it still covers the point: so a beam reaches the side wall.
		// What a slide gives a point goes on to its neighbours, so the kinds don't depend on the test order.
		// False when none is left.
		bool NextSlide(Pass &p)
		{
			Current &c = p.current;
			while (!c.slides.empty())
			{
				Slide s = c.slides.back();
				c.slides.pop_back();
				const EdgePoint &a = p.points->At(s.miss), &b = p.points->At(s.other);
				int kinds = s.kinds & ~p.kinds[s.miss];
				// A side wall at the edge: just above it where the hull stands over the edge (pixelsurf, pixelwalk), just under it for the rest.
				int px = kinds & (KIND_PIXELSURF | KIND_PIXELSURF_WALK_IN | KIND_PIXELWALK | KIND_PIXELWALK_EXACT), rest = kinds & ~px;
				const float flat[3] = {a.normal[0], a.normal[1], 0.0f};
				kinds = 0;
				if (px && BSPSeam::SideWallAt(a.pos, flat, a.pos[2] + 0.04f))
				{
					kinds |= px;
				}
				if (rest && BSPSeam::SideWallAt(a.pos, flat, a.pos[2] - 1.04f))
				{
					kinds |= rest;
				}
				if (!kinds)
				{
					continue;
				}
				c.dir = (b.pos[0] - a.pos[0]) * -a.normal[1] + (b.pos[1] - a.pos[1]) * a.normal[0] > 0.0f ? 1.0f : -1.0f;
				c.miss = s.miss;
				c.slide = kSlide * 0.5f;
				c.wanted = kinds;
				c.got = 0;
				c.test.Start(a, c.dir * c.slide, kinds, p.values);
				return true;
			}
			return false;
		}

		// Not a whole point: one can take 50 ms.
		void RunSome(Pass &p)
		{
			const Points &pts = *p.points;
			Current &c = p.current;
			if (c.point < 0)
			{
				std::pop_heap(p.order.begin(), p.order.end(), std::greater<>());
				c.point = p.order.back().second;
				p.order.pop_back();
				c.own = true;
				c.gained.clear();
				c.test.Start(pts.At(c.point), 0.0f, -1, p.values);
			}
			if (c.test.Step())
			{
				return;
			}
			if (c.own)
			{
				c.own = false;
				p.kinds[c.point] = c.test.kinds;
				SlideNeighbours(p, c.point, c.test.kinds);
				for (int step : {-1, 1})
				{
					int beside = -1, kinds = 0;
					ForNextStretch(pts, c.point, step,
								   [&](int j)
								   {
									   beside = j;
									   kinds |= (std::max)(p.kinds[j], 0);
								   });
					if (kinds & ~c.test.kinds)
					{
						c.slides.push_back({c.point, beside, kinds});
					}
				}
			}
			else
			{
				c.got |= c.test.kinds;
				c.slide += kSlide * 0.5f;
				if (c.slide <= kSlide && (c.wanted & ~c.got))
				{
					c.test.Start(pts.At(c.miss), c.dir * c.slide, c.wanted & ~c.got, p.values);
					return;
				}
				if (c.got)
				{
					p.kinds[c.miss] |= c.got;
					c.gained.push_back({c.miss, c.got});
					SlideNeighbours(p, c.miss, c.got);
				}
			}
			if (!NextSlide(p))
			{
				c.point = -1;
			}
		}

		// Untested points nearest origin first (null: in point order).
		void Order(Pass &p, const float *origin)
		{
			const Points &pts = *p.points;
			p.order.clear();
			for (int i = 0; i < pts.Count(); ++i)
			{
				if (p.kinds[i] != -1 || i == p.current.point)
				{
					continue;
				}
				float d = 0.0f;
				if (origin)
				{
					const float *r = pts.At(i).pos;
					d = (r[0] - origin[0]) * (r[0] - origin[0]) + (r[1] - origin[1]) * (r[1] - origin[1]) + (r[2] - origin[2]) * (r[2] - origin[2]);
				}
				p.order.push_back({d, i});
			}
			std::make_heap(p.order.begin(), p.order.end(), std::greater<>());
		}

		bool CacheOk();

		// <cacheDir>/<map>/: one file per BSP version, extension build and pass.
		std::string MapDir()
		{
			return g_cacheDir + "/" + g_map;
		}

		// <BSP key>_<build key>_: the start of every current file's name in MapDir.
		std::string CurrentPrefix()
		{
			char prefix[32];
			snprintf(prefix, sizeof(prefix), "%08x_%08x_", g_bspKey, g_buildKey);
			return prefix;
		}

		std::array<float, 5> FileValues(const MoveValues &v)
		{
			return {v.frametime, v.gravity, v.airaccelerate, v.maxspeed, v.surfFix ? 1.0f : 0.0f};
		}

		std::string CachePath(const Pass &p)
		{
			Crc key;
			key.Add(&kFormat, sizeof(kFormat));
			key.Add(&p.spacing, sizeof(p.spacing));
			std::array<float, 5> values = FileValues(p.values);
			key.Add(values.data(), sizeof(values));
			char name[16];
			snprintf(name, sizeof(name), "%08x.bin", key.Done());
			return MapDir() + "/" + CurrentPrefix() + name;
		}

		bool IsHex8(const std::string &s, size_t at)
		{
			return at + 8 <= s.size() && std::all_of(s.begin() + at, s.begin() + at + 8, [](char c) { return std::isxdigit((unsigned char)c); });
		}

		// Unused for this long, another BSP version's or extension build's file is stale.
		// Servers on other builds can share the folder: a load marks a file used.
		constexpr auto kStaleAfter = std::chrono::hours(24 * 30);

		bool OlderThan(const fs::path &path, fs::file_time_type::duration age)
		{
			std::error_code ec;
			fs::file_time_type t = fs::last_write_time(path, ec);
			return !ec && fs::file_time_type::clock::now() - t > age;
		}

		// Files of this map's other BSP versions and extension builds unused for kStaleAfter:
		// in MapDir, and in the flat <map>_<8 hex>_<8 hex>.bin layout of earlier builds. And crashed saves' temp files.
		void PruneStale()
		{
			std::string current = CurrentPrefix();
			std::vector<fs::path> stale;
			auto scan = [&](const std::string &dir, const char *ext, auto isStale)
			{
				std::error_code ec;
				for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
				{
					const fs::path &path = it->path();
					std::string name = path.filename().string();
					if (it->is_regular_file(ec) && path.extension() == ext && isStale(path, name))
					{
						stale.push_back(path);
					}
				}
			};
			scan(MapDir(), ".bin", [&](const fs::path &path, const std::string &name)
				 { return name.compare(0, current.size(), current) != 0 && OlderThan(path, kStaleAfter); });
			// A crashed save's. Another server sharing the folder may be writing a younger one.
			scan(MapDir(), ".tmp", [](const fs::path &path, const std::string &) { return OlderThan(path, std::chrono::hours(1)); });
			scan(g_cacheDir, ".bin",
				 [&](const fs::path &path, const std::string &name)
				 {
					 size_t stem = name.size() - 4; // <map>_XXXXXXXX_XXXXXXXX
					 return stem == g_map.size() + 18 && name.compare(0, g_map.size(), g_map) == 0 && name[g_map.size()] == '_'
							&& IsHex8(name, g_map.size() + 1) && name[g_map.size() + 9] == '_' && IsHex8(name, g_map.size() + 10)
							&& OlderThan(path, kStaleAfter);
				 });
			for (const fs::path &path : stale)
			{
				std::error_code ec;
				fs::remove(path, ec);
			}
		}

		// "BSPO", format, BSP key, build key, spacing, values, point count, points' CRC; a kind per point follows it.
		std::string Header(const Pass &p)
		{
			std::string h("BSPO", 4);
			auto put = [&h](const void *v, size_t n) { h.append(static_cast<const char *>(v), n); };
			std::array<float, 5> values = FileValues(p.values);
			uint32_t count = (uint32_t)p.points->Count(), crc = p.points->Crc();
			put(&kFormat, 4);
			put(&g_bspKey, 4);
			put(&g_buildKey, 4);
			put(&p.spacing, 4);
			put(values.data(), sizeof(values));
			put(&count, 4);
			put(&crc, 4);
			return h;
		}

		bool WriteKinds(const Pass &p, const std::vector<int> &kinds)
		{
			std::error_code ec;
			fs::create_directories(MapDir(), ec);
			std::string path = CachePath(p);
			// Per process: servers sharing the folder don't write into each other's file.
			char pid[32];
			snprintf(pid, sizeof(pid), ".%ld.tmp", (long)getpid());
			std::string tmp = path + pid;
			FILE *f = fopen(tmp.c_str(), "wb");
			bool ok = f != nullptr;
			if (f)
			{
				std::string h = Header(p);
				ok = fwrite(h.data(), 1, h.size(), f) == h.size() && fwrite(kinds.data(), sizeof(int), kinds.size(), f) == kinds.size();
				ok = fclose(f) == 0 && ok;
			}
			if (ok)
			{
				remove(path.c_str());
				ok = rename(tmp.c_str(), path.c_str()) == 0;
			}
			if (!ok)
			{
				remove(tmp.c_str());
				if (!g_warnedSave)
				{
					g_warnedSave = true;
					SMHost::LogError("Seam overlay pass not saved to %s", path.c_str());
				}
			}
			return ok;
		}

		// False without a file of this map, build and values.
		bool ReadKinds(const Pass &p, std::vector<int> &kinds)
		{
			FILE *f = fopen(CachePath(p).c_str(), "rb");
			if (!f)
			{
				return false;
			}
			std::string want = Header(p), got(want.size(), '\0');
			kinds.resize(p.points->Count());
			bool ok = fread(&got[0], 1, got.size(), f) == got.size() && got == want
					  && fread(kinds.data(), sizeof(int), kinds.size(), f) == kinds.size() && fgetc(f) == EOF;
			fclose(f);
			return ok && std::all_of(kinds.begin(), kinds.end(), [](int k) { return k == -1 || (k & ~kAllKinds) == 0; });
		}

		size_t Untested(const std::vector<int> &kinds)
		{
			return std::count(kinds.begin(), kinds.end(), -1);
		}

		// A finished pass stays in memory for the map whether or not it could be saved.
		void Save(Pass &p)
		{
			p.saved = true;
			if (CacheOk() && WriteKinds(p, p.kinds))
			{
				PruneStale();
			}
		}

		// Never over a file with as much or more.
		void SaveUnfinished(const Pass &p)
		{
			// Without the running point and what its slides gave: it's tested again.
			std::vector<int> kinds = p.kinds;
			if (p.current.point >= 0)
			{
				for (const auto &[point, gained] : p.current.gained)
				{
					kinds[point] &= ~gained;
				}
				kinds[p.current.point] = -1;
			}
			size_t untested = Untested(kinds);
			if (untested == kinds.size() || !CacheOk())
			{
				return;
			}
			std::vector<int> saved;
			if (!ReadKinds(p, saved) || Untested(saved) > untested)
			{
				WriteKinds(p, kinds);
			}
		}

		void Load(Pass &p)
		{
			std::vector<int> kinds;
			if (!CacheOk() || !ReadKinds(p, kinds))
			{
				return;
			}
			p.saved = Untested(kinds) == 0;
			p.kinds = std::move(kinds);
			// Used: PruneStale of a server on another build leaves it.
			std::error_code ec;
			fs::last_write_time(CachePath(p), fs::file_time_type::clock::now(), ec);
		}

		Pass &NewPass(const MoveValues &values, float spacing, const Points &points)
		{
			g_passes.emplace_back();
			Pass &p = g_passes.back();
			p.values = values;
			p.spacing = spacing;
			p.points = &points;
			p.kinds.assign(points.Count(), -1);
			return p;
		}

		// The next bit while hibernating: the active pass, then the queued values not done on this map. False when there is none.
		bool WorkSome()
		{
			if (!g_mapReady)
			{
				return false;
			}
			if (g_active && !g_active->Done())
			{
				RunSome(*g_active);
				if (g_active->Done())
				{
					Save(*g_active);
				}
				return true;
			}
			for (QueueEntry &q : g_queue)
			{
				if (q.done)
				{
					continue;
				}
				const Points *pts = BSPSeam::WallEdgePoints(q.spacing);
				if (!pts)
				{
					return false; // the edges are still being built
				}
				if (!pts->Count())
				{
					q.done = true;
					continue;
				}
				Pass *p = FindPass(q.values, q.spacing);
				if (!p)
				{
					p = &NewPass(q.values, q.spacing, *pts);
					Load(*p);
					Order(*p, nullptr);
				}
				if (p->Done())
				{
					q.done = true;
					continue;
				}
				RunSome(*p);
				if (p->Done())
				{
					Save(*p);
					q.done = true;
				}
				return true;
			}
			return false;
		}

		bool FileCrc(const char *path, uint32_t &out)
		{
			FILE *f = fopen(path, "rb");
			if (!f)
			{
				return false;
			}
			Crc crc;
			std::vector<char> buf(1 << 16);
			size_t n;
			while ((n = fread(buf.data(), 1, buf.size(), f)) > 0)
			{
				crc.Add(buf.data(), n);
			}
			fclose(f);
		// Also when this fails: the old pass has other values.
		g_active = nullptr;
			out = crc.Done();
			return true;
		}

		// The lump directory, the size and the entity lump: a recompile moves lumps, an entity edit changes the entity lump.
		bool BspKey(uint32_t &out)
		{
			const BSPFile::Header *header = BSPLumps::Header();
			int64_t size = BSPLumps::FileSize();
			if (!header || size < 0)
			{
				return false;
			}
			const std::string &ents = BSPLumps::EntityRaw();
			Crc crc;
			crc.Add(header->raw, sizeof(header->raw));
			crc.Add(&size, sizeof(size));
			crc.Add(ents.data(), ents.size());
			out = crc.Done();
			return true;
		}

		bool CacheOk()
		{
			if (!g_keyTried)
			{
				g_keyTried = true;
				g_cacheOk = g_buildKey != 0 && BSPLumps::IsLoaded(g_mapName.c_str()) && BspKey(g_bspKey);
				if (!g_cacheOk && !g_warnedKey)
				{
					g_warnedKey = true;
					SMHost::LogError("Seam overlay passes of %s not saved: its BSP lumps didn't load, or no extension build key", g_mapName.c_str());
				}
			}
			return g_cacheOk;
		}
	} // namespace

	int Start(const MoveValues &values, float spacing, const float *origin, bool useCache)
	{
		if (!g_mapReady)
		{
			return -1;
		}
		const Points *pts = BSPSeam::WallEdgePoints(spacing);
		if (!pts)
		{
			return -2;
		}
		if (!pts->Count())
		{
			return -1;
		}
		Pass *p = FindPass(values, spacing);
		if (!p)
		{
			p = &NewPass(values, spacing, *pts);
			if (useCache)
			{
				Load(*p);
			}
		}
		else if (!useCache)
		{
			p->kinds.assign(p->kinds.size(), -1);
			p->current = Current();
			p->saved = false;
		}
		g_active = p;
		Order(*p, origin);
		if (p->Done())
		{
			if (!p->saved)
			{
				Save(*p);
			}
			return 1;
		}
		return 0;
	}

	int Nearest(const float origin[3])
	{
		if (!g_active)
		{
			return -1;
		}
		Order(*g_active, origin);
		return g_active->Left();
	}

	int Step(float seconds)
	{
		if (!g_active)
		{
			return -1;
		}
		auto until = BSPUtil::Deadline(seconds);
		while (!g_active->Done() && std::chrono::steady_clock::now() < until)
		{
			RunSome(*g_active);
		}
		if (g_active->Done() && !g_active->saved)
		{
			Save(*g_active);
		}
		return g_active->Left();
	}

	int KindCount()
	{
		return g_active ? (int)g_active->kinds.size() : -1;
	}

	int KindsAt(int point)
	{
		int kinds = g_active->kinds[point];
		return kinds < 0 ? -1 : Strongest(kinds);
	}

	void Queue(const MoveValues &values, float spacing)
	{
		for (const QueueEntry &q : g_queue)
		{
			if (q.values == values && q.spacing == spacing)
			{
				return;
			}
		}
		g_queue.push_back({values, spacing, false});
	}

	void OnLoad(const char *extensionPath)
	{
		if (!FileCrc(extensionPath, g_buildKey))
		{
			g_buildKey = 0;
		}
	}

	void Work(std::chrono::steady_clock::time_point until)
	{
		while (std::chrono::steady_clock::now() < until && WorkSome())
		{
		}
	}

	void OnMapStart(const char *mapname, const char *cacheDir)
	{
		g_mapName = g_map = mapname;
		std::replace(g_map.begin(), g_map.end(), '/', '_');
		std::replace(g_map.begin(), g_map.end(), '\\', '_');
		g_cacheDir = cacheDir;
		g_keyTried = g_cacheOk = false;
		g_mapReady = true;
	}

	void OnMapEnd()
	{
		for (const Pass &p : g_passes)
		{
			if (!p.Done())
			{
				SaveUnfinished(p);
			}
		}
		g_mapReady = false;
		g_active = nullptr;
		g_passes.clear();
		g_queue.clear();
	}
} // namespace BSPOverlay
