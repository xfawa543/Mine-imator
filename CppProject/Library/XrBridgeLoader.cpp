// XrBridgeLoader.cpp - S2-B in-process render bridge loader.
//
// Loads xr_bridge.dll (built locally from XGraphics sources, never shipped
// or committed) from the executable's directory when present, and forwards
// per-frame render calls to it through a small C ABI. When the DLL is
// absent every function below returns 0 and default behavior is unchanged,
// so the CI leak audit stays clean: this file contains no XGraphics code,
// only pointer plumbing into MI's own vertex buffers.
//
// Frame flow (called from xr_bridge_frame() on each export frame):
//   lib_xr_bridge_init(w, h, prefix)          once
//   lib_xr_bridge_begin_frame(cam...)         per frame
//     lib_xr_bridge_set_matrix(world m16)     per item
//     lib_xr_bridge_set_shape_matrix(m16)     per BODYPART shape
//     lib_xr_bridge_draw_vbuffer(vb, tint, isShape)
//   lib_xr_bridge_end_frame()                 renders + writes BMP
//
// Matrix convention: column-major (GameMaker), v' = M * v, translation
// m[12..14]. Shape matrices are composed world * shape inside the DLL,
// identical to the S2-A receiver. The DLL applies the MI Z-up -> Y-up
// permutation (S*M*S) and vertex y/z swaps internally.

#include "Generated/Scripts.hpp"
#include "Asset/Sprite.hpp"
#include "Asset/Surface.hpp"
#include "Render/Texture.hpp"

#include <set>

#include "Asset/VertexBuffer.hpp"
#include "Render/Mesh.hpp"
#include "Render/Vertex.hpp"
#include "Render/Texture.hpp"
#include "Render/TexturePage.hpp"
#include "Render/GraphicsApiHandler.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <vector>
#include <unordered_map>
#include <QHash>

namespace CppProject
{
	// xr_bridge.dll C ABI.
	typedef int  (*XrInitFn)(int, int, const char*);
	typedef int  (*XrBeginFrameFn)(double, double, double, double, double, double, double, double, double, double);
	typedef void (*XrSetMatrixFn)(const double*);
	typedef void (*XrDrawMeshFn)(const void*, int, int, const void*, int, int);
	typedef int  (*XrEndFrameFn)(int);
	typedef int  (*XrReadFrameFn)(uint8_t*, int, int);
	typedef int  (*XrTexFn)(uint64_t, int, int, const uint8_t*);
	typedef void (*XrSetTexFn)(uint64_t);
	typedef void (*XrSetUvRectFn)(double, double, double, double);
	typedef void (*XrRegTexFn)(uint64_t, uint64_t);
	typedef void (*XrRegTex2Fn)(uint64_t, uint64_t, double, double, double, double);
	typedef void (*XrSetTexForFn)(uint64_t);
	typedef void (*XrSetBgFn)(double);
	typedef void (*XrSetBgImageFn)(double, double, double, double, double);
	typedef void (*XrSetDrawStateFn)(double, double, double, double, double);
	typedef void (*XrSetDrawStateGlowFn)(double, double, double, double);
	typedef void (*XrSetAlphaFn)(double);
	typedef void (*XrSetColorFn)(double);
	typedef void (*XrSetMixFn)(double, double);
// S77: the item's keyframed scale (the pupil's vertical sliver)
typedef void (*XrSetItemScaleFn)(double, double, double);
	typedef void (*XrLightsFn)(int, const double*, double, double, double, double, double, double, double);

	static HMODULE s_bridge = nullptr;
	static XrInitFn s_init = nullptr;
	static bool s_tried = false;
	static XrBeginFrameFn s_begin = nullptr;
	static XrSetMatrixFn s_setMatrix = nullptr;
	static XrSetMatrixFn s_setShape = nullptr;
	static XrDrawMeshFn s_draw = nullptr;
	static XrEndFrameFn s_end = nullptr;
	static XrReadFrameFn s_read = nullptr;
	static XrTexFn s_texUp = nullptr;
	static XrSetTexFn s_setTex = nullptr;
	static XrSetUvRectFn s_setUv = nullptr;
	static XrRegTexFn s_regTex = nullptr;
	static XrRegTex2Fn s_regTex2 = nullptr; // optional: + sprite uvRect
	static XrSetTexForFn s_setTexFor = nullptr;
	static XrSetBgFn s_setBg = nullptr;           // S4t: optional (older dlls)
	static XrSetBgImageFn s_setBgImage = nullptr; // S4t: optional (older dlls)
	static XrSetAlphaFn s_setDrawAlpha = nullptr; // S4v: optional (older dlls)
	static XrSetDrawStateFn s_setDrawState = nullptr; // S53c: batched draw state (5 args)
	static XrSetDrawStateGlowFn s_setDrawStateGlow = nullptr; // S56: glow state (4 args)
	static XrSetColorFn s_setDrawColor = nullptr; // S29: optional (older dlls)
	static XrSetMixFn s_setDrawMix = nullptr;     // S30: optional (older dlls)
	static XrSetColorFn s_setDrawEmissive = nullptr; // S38: optional (older dlls)
	static XrSetItemScaleFn s_setItemScale = nullptr; // S77: the item's keyframed scale
	static XrLightsFn s_lights = nullptr;         // S36: optional (older dlls)
	// S83: per-draw color transforms + the camera overlay (optional; absent
	// in older xr_bridge.dll builds).
	typedef void (*XrSetColorsExtFn)(double, double, double, double, double);
	typedef void (*XrSetOverlayFn)(double, double);
	typedef void (*XrBloomFn)(double, double, double, double, double, double, double, double);
	typedef void (*XrCAFn)(double, double, double, double, double, double);
	typedef void (*XrLensDirtFn)(double, double, double, double, double, double,
		double, double, double, const uint8_t*);
	typedef void (*XrDofFn)(double, double, double, double, double, double, double,
		double, double, double, double, double, double, double, double, double,
		double, double, double, double);
	typedef void (*XrDistortFn)(double, double, double, double);
	typedef void (*XrCCFn)(double, double, double, double, double, double);
	typedef void (*XrGrainVignetteFn)(double, double, double, double, double, double, double, double, double, double);
	typedef void (*XrSetCullFn)(double);
	typedef void (*XrSetBlendFn)(double, double); // S100: per-draw blend factors
	static XrSetColorsExtFn s_setColorsExt = nullptr;
	static XrSetOverlayFn s_setOverlay = nullptr;
	static XrBloomFn s_setBloom = nullptr;
	static XrCAFn s_setCA = nullptr;
	static XrLensDirtFn s_setLensDirt = nullptr;
	static XrDofFn s_setDof = nullptr;
	static XrDistortFn s_setDistort = nullptr;
	static XrCCFn s_setCC = nullptr;
	static XrGrainVignetteFn s_setGrainVignette = nullptr;
	static XrSetCullFn s_setDrawCull = nullptr;
	static XrSetBlendFn s_setDrawBlend = nullptr; // S100: optional (older dlls)
	static int s_frameIndex = 0;

	static bool LoadBridge()
	{
		if (s_tried)
			return s_bridge != nullptr;
		s_tried = true;
		wchar_t exePath[MAX_PATH];
		if (!GetModuleFileNameW(nullptr, exePath, MAX_PATH))
			return false;
		std::wstring dir(exePath);
		const size_t slash = dir.find_last_of(L"\\/");
		if (slash == std::wstring::npos)
			return false;
		dir = dir.substr(0, slash + 1) + L"xr_bridge.dll";
		s_bridge = LoadLibraryW(dir.c_str());
		if (!s_bridge)
			return false;
		s_init = (XrInitFn)GetProcAddress(s_bridge, "xr_bridge_init");
		s_begin = (XrBeginFrameFn)GetProcAddress(s_bridge, "xr_bridge_begin_frame");
		s_setMatrix = (XrSetMatrixFn)GetProcAddress(s_bridge, "xr_bridge_set_matrix");
		s_setShape = (XrSetMatrixFn)GetProcAddress(s_bridge, "xr_bridge_set_shape_matrix");
		s_draw = (XrDrawMeshFn)GetProcAddress(s_bridge, "xr_bridge_draw_mesh");
		s_end = (XrEndFrameFn)GetProcAddress(s_bridge, "xr_bridge_end_frame");
		s_read = (XrReadFrameFn)GetProcAddress(s_bridge, "xr_bridge_read_frame");
		s_texUp = (XrTexFn)GetProcAddress(s_bridge, "xr_bridge_tex");
		s_setTex = (XrSetTexFn)GetProcAddress(s_bridge, "xr_bridge_set_texture");
		s_setUv = (XrSetUvRectFn)GetProcAddress(s_bridge, "xr_bridge_set_uvrect");
		s_regTex = (XrRegTexFn)GetProcAddress(s_bridge, "xr_bridge_register_item_tex");
		s_regTex2 = (XrRegTex2Fn)GetProcAddress(s_bridge, "xr_bridge_register_item_tex2");
		s_setTexFor = (XrSetTexForFn)GetProcAddress(s_bridge, "xr_bridge_set_tex_for");
		// S4t: optional exports - absent in older xr_bridge.dll builds.
		s_setBg = (XrSetBgFn)GetProcAddress(s_bridge, "xr_bridge_set_bg");
		s_setBgImage = (XrSetBgImageFn)GetProcAddress(s_bridge, "xr_bridge_set_bg_image");
		s_setDrawAlpha = (XrSetAlphaFn)GetProcAddress(s_bridge, "xr_bridge_set_draw_alpha");
	s_setDrawState = (XrSetDrawStateFn)GetProcAddress(s_bridge, "xr_bridge_set_draw_state");
	s_setDrawStateGlow = (XrSetDrawStateGlowFn)GetProcAddress(s_bridge, "xr_bridge_set_draw_state_glow");
	// S83: optional - absent in older dlls
	s_setColorsExt = (XrSetColorsExtFn)GetProcAddress(s_bridge, "xr_bridge_set_draw_colors_ext");
	s_setOverlay = (XrSetOverlayFn)GetProcAddress(s_bridge, "xr_bridge_set_overlay");
	s_setBloom = (XrBloomFn)GetProcAddress(s_bridge, "xr_bridge_set_bloom");
	s_setCA = (XrCAFn)GetProcAddress(s_bridge, "xr_bridge_set_ca");
	s_setLensDirt = (XrLensDirtFn)GetProcAddress(s_bridge, "xr_bridge_set_lens_dirt");
	s_setDof = (XrDofFn)GetProcAddress(s_bridge, "xr_bridge_set_dof");
	s_setDistort = (XrDistortFn)GetProcAddress(s_bridge, "xr_bridge_set_distort");
	s_setCC = (XrCCFn)GetProcAddress(s_bridge, "xr_bridge_set_cc");
	s_setGrainVignette = (XrGrainVignetteFn)GetProcAddress(s_bridge, "xr_bridge_set_grain_vignette");
	s_setDrawCull = (XrSetCullFn)GetProcAddress(s_bridge, "xr_bridge_set_draw_cull");
	// S100: optional - absent in older dlls
	s_setDrawBlend = (XrSetBlendFn)GetProcAddress(s_bridge, "xr_bridge_set_draw_blend");
		s_setDrawColor = (XrSetColorFn)GetProcAddress(s_bridge, "xr_bridge_set_draw_color");
		s_setDrawMix = (XrSetMixFn)GetProcAddress(s_bridge, "xr_bridge_set_draw_mix");
		// S77: the item's keyframed scale (optional; absent in older dlls)
		s_setItemScale = (XrSetItemScaleFn)GetProcAddress(s_bridge, "xr_bridge_set_item_scale");
		s_setDrawEmissive = (XrSetColorFn)GetProcAddress(s_bridge, "xr_bridge_set_draw_emissive");
		s_lights = (XrLightsFn)GetProcAddress(s_bridge, "xr_bridge_set_lights");
		if (!s_init || !s_begin || !s_setMatrix || !s_setShape || !s_draw || !s_end || !s_read || !s_texUp || !s_setTex || !s_setUv || !s_regTex || !s_setTexFor)
		{
			s_bridge = nullptr;
			return false;
		}
		return true;
	}

	// S4: diagnostics file (<prefix>\xr_loader_log.txt), set at init.
	static std::string s_diagPath;

	// S52c: diagnostics are opt-in now - XrDiag ran per registration per
	// frame with an fopen/fclose per line (~0.3 ms each, measured), which
	// flooded hundreds of lines per frame during exports.
	static bool s_diagDone = false;
	static bool s_diagOn = false;

	static void XrDiag(const std::string& msg)
	{
		if (s_diagPath.empty())
			return;
		if (!s_diagDone)
		{
			char b[8] = "";
			GetEnvironmentVariableA("XFAWA_LOADER_DIAG", b, sizeof(b));
			s_diagOn = (b[0] == '1');
			s_diagDone = true;
		}
		if (!s_diagOn)
			return;
		FILE* f = fopen(s_diagPath.c_str(), "ab");
		if (f)
		{
			fputs((msg + "\r\n").c_str(), f);
			fclose(f);
		}
	}

	// Initializes the bridge (hidden GL surface + mesh backend) and stores
	// the BMP output prefix. Returns 1 on success, 0 when the DLL is absent
	// or initialization failed.
	RealType lib_xr_bridge_init(RealType width, RealType height, StringType prefix)
	{
		if (!LoadBridge())
			return 0;
		const QByteArray u8 = ((QString)prefix).toUtf8();
		s_diagPath = std::string(u8.constData()) + "\\xr_loader_log.txt";
		XrDiag("init ok");
		s_frameIndex = 0;
		return (RealType)s_init((int)(IntType)width, (int)(IntType)height, u8.constData());
	}

	// Camera convention (identical to xr_anim_dump): from = world_pos,
	// to = (0,1,0) transformed by the camera matrix, up = cm[8..10],
	// fov = max(1, CAM_FOV).
	RealType lib_xr_bridge_begin_frame(RealType fov, RealType fx, RealType fy, RealType fz,
		RealType tx, RealType ty, RealType tz, RealType ux, RealType uy, RealType uz)
	{
		if (!s_begin)
			return 0;
		return (RealType)s_begin((double)fov, (double)fx, (double)fy, (double)fz,
			(double)tx, (double)ty, (double)tz, (double)ux, (double)uy, (double)uz);
	}

	// Current item world matrix (matrix_render), column-major 16 floats.
	RealType lib_xr_bridge_set_matrix(RealType m0, RealType m1, RealType m2, RealType m3,
		RealType m4, RealType m5, RealType m6, RealType m7,
		RealType m8, RealType m9, RealType m10, RealType m11,
		RealType m12, RealType m13, RealType m14, RealType m15)
	{
		if (!s_setMatrix)
			return 0;
		const double m[16] = { (double)m0, (double)m1, (double)m2, (double)m3,
			(double)m4, (double)m5, (double)m6, (double)m7,
			(double)m8, (double)m9, (double)m10, (double)m11,
			(double)m12, (double)m13, (double)m14, (double)m15 };
		s_setMatrix(m);
		return 1;
	}

	// Current BODYPART shape-local matrix (shape.matrix); identity default.
	RealType lib_xr_bridge_set_shape_matrix(RealType m0, RealType m1, RealType m2, RealType m3,
		RealType m4, RealType m5, RealType m6, RealType m7,
		RealType m8, RealType m9, RealType m10, RealType m11,
		RealType m12, RealType m13, RealType m14, RealType m15)
	{
		if (!s_setShape)
			return 0;
		const double m[16] = { (double)m0, (double)m1, (double)m2, (double)m3,
			(double)m4, (double)m5, (double)m6, (double)m7,
			(double)m8, (double)m9, (double)m10, (double)m11,
			(double)m12, (double)m13, (double)m14, (double)m15 };
		s_setShape(m);
		return 1;
	}

	// Queues every mesh of a vertex buffer with the current matrix.
	// tint: GML color (0xBBGGRR) baked into vertex RGB like the dump does,
	// -1 = white. isShape: 1 = compose world * shape.matrix.
	// Returns the queued mesh count, < 0 on unavailable CPU data.
	RealType lib_xr_bridge_draw_vbuffer(RealType vbufferId, RealType tint, RealType isShape)
	{
		if (!s_draw)
			return 0;
		VertexBuffer* vb = FindVertexBuffer((IntType)vbufferId);
		if (!vb)
			return 0;

		float tr = 1.0f, tg = 1.0f, tb = 1.0f;
		const bool bake = tint >= 0;
		if (bake)
		{
			const quint32 t = (quint32)(IntType)tint;
			tr = (float)(t & 0xFF) / 255.0f;
			tg = (float)((t >> 8) & 0xFF) / 255.0f;
			tb = (float)((t >> 16) & 0xFF) / 255.0f;
		}

		const int stride = (int)sizeof(Vertex);
		int queued = 0;
		for (const Mesh<>* mesh : vb->meshes)
		{
			if (mesh->numVertices <= 0 || !mesh->vertexData.Data())
			{
				// XRDEFB: a non-empty mesh without CPU data was silently
				// dropped here (pre-fix: >MAX_BATCH_INDICES meshes whose CPU
				// copies Complete() freed; native drew them from GPU buffers).
				// Post-fix (bridge mode keeps CPU data) this must stay empty.
				if (mesh->numVertices > 0)
				{
					static int sCpuMiss = 0;
					if (sCpuMiss < 20)
					{
						sCpuMiss++;
						QFile mf(environment_get_variable("XR_BRIDGE") + "_cpumiss.txt");
						if (mf.open(QIODevice::Append | QIODevice::Text))
						{
							QTextStream ts(&mf);
							ts << "CPUMISS vb=" << (qint64)vb << " verts=" << mesh->numVertices
								<< " idx=" << mesh->numIndices << "\n";
						}
					}
				}
				continue;
			}
			const void* vd = mesh->vertexData.Data();
			std::vector<uchar> baked;
			if (bake)
			{
				// Copy + bake tint into vertex RGB (bytes [r,g,b,a], r low),
				// same convention as lib_xr_vbuffer_save.
				const Vertex* src = mesh->vertexData.Data();
				baked.resize((size_t)mesh->numVertices * sizeof(Vertex));
				Vertex* dst = (Vertex*)baked.data();
				for (qint32 v = 0; v < mesh->numVertices; v++)
				{
					dst[v] = src[v];
					const quint32 c = src[v].color;
					const quint32 r = (quint32)((float)(c & 0xFF) * tr + 0.5f);
					const quint32 g = (quint32)((float)((c >> 8) & 0xFF) * tg + 0.5f);
					const quint32 b = (quint32)((float)((c >> 16) & 0xFF) * tb + 0.5f);
					dst[v].color = (c & 0xFF000000u) | (b << 16) | (g << 8) | r;
				}
				vd = baked.data();
			}
			// S90e: the vbuffer ground truth dump - the vertex span of EVERY
			// mesh handed to the dll, with the vbuffer id. The eyelid hunt:
			// the dll received 408-unit-span data for a ~4-unit eyelid box;
			// this dump decides whether the garbage was born here (the
			// vbuffer/map) or appeared later (the dll's math).
			{
				const Vertex* fv = (const Vertex*)vd;
				float bx0 = 1e30f, bx1 = -1e30f, by0 = 1e30f, by1 = -1e30f, bz0 = 1e30f, bz1 = -1e30f;
				for (qint32 v = 0; v < mesh->numVertices; v++)
				{
					const float x = fv[v].x, y = fv[v].y, z = fv[v].z;
					if (x < bx0) bx0 = x; if (x > bx1) bx1 = x;
					if (y < by0) by0 = y; if (y > by1) by1 = y;
					if (z < bz0) bz0 = z; if (z > bz1) bz1 = z;
				}
				const float sx = bx1 - bx0, sy = by1 - by0, sz = bz1 - bz0;
				if (sx > 100.0f || sy > 100.0f || sz > 100.0f)
				{
					static qint64 s_lastDump = 0;
					qint64 now = QDateTime::currentMSecsSinceEpoch();
					if (now - s_lastDump > 500)
					{
						s_lastDump = now;
						StringType dumpPath = environment_get_variable("XR_BRIDGE") + "_vbspan.txt";
						QFile df(dumpPath);
						if (df.open(QIODevice::Append | QIODevice::Text))
						{
							QTextStream ts(&df);
							ts << "VBSPAN vb=" << (qint64)vb << " verts=" << mesh->numVertices
								<< " span=(" << sx << "," << sy << "," << sz << ")"
								<< " bbox=(" << bx0 << ".." << bx1 << ", " << by0 << ".." << by1 << ", " << bz0 << ".." << bz1 << ")"
								<< " firstvert=(" << fv[0].x << "," << fv[0].y << "," << fv[0].z << ")\n";
							df.close();
						}
					}
				}
			}
			s_draw(vd, mesh->numVertices, stride,
				mesh->numIndices > 0 ? mesh->indexData.Data() : nullptr,
				mesh->numIndices, isShape != 0 ? 1 : 0);
			queued++;
		}
		return (RealType)queued;
	}

	// S3: copies the pending xr frame into the encoder's RGBA buffer.
	// Returns true when a bridge frame was consumed, false when the caller
	// should fall back to the native surface readback.
	bool XrBridgeTakeFrame(uchar* dst, IntType w, IntType h)
	{
		if (!s_read || !dst)
			return false;
		return s_read((uint8_t*)dst, (int)w, (int)h) != 0;
	}

	// Renders the queued frame, writes <prefix>\xr_<frame>.bmp, returns
	// the render+readback time in milliseconds (int).
	RealType lib_xr_bridge_end_frame()
	{
		if (!s_end)
			return 0;
		const int ms = s_end(s_frameIndex++);
		return (RealType)ms;
	}

	// ==== S4 texture upload helpers (shared by auto_tex + reg_shape) ====
	// S138: the once-only page upload gate was REMOVED (version-tracked
	// re-pushes via XrPushPageIfCurrent now; see the note above).

	static bool XrUploadQImage(const QImage& img, uint64_t key)
	{
		if (!s_texUp || img.isNull())
			return false;
		// S138 DIAG: dump the first pushes as PNG (lossless, no channel
		// reinterpretation) + log the QImage format - the ground truth of
		// what the exe pushes vs what the GL texture ends up holding.
		{
			static int sPushDump = -1;
			if (sPushDump < 0)
				sPushDump = (environment_get_variable("XR_PUSH_DUMP") == "1") ? 1 : 0;
			if (sPushDump == 1 && img.width() >= 64 && img.height() >= 64)
			{
				static int sPushCount = 0;
				static std::set<uint64_t> sPushedKeys;
				if (sPushCount < 16 && !sPushedKeys.count(key))
				{
					sPushedKeys.insert(key);
					sPushCount++;
					img.save("pushdump_" + QString::number(sPushCount) + "_key" + QString::number((qulonglong)key) + "_" + QString::number(img.width()) + "x" + QString::number(img.height()) + "_fmt" + QString::number(img.format()) + ".png");
				}
			}
		}
		const int w = img.width(), h = img.height();
		QByteArray rgba((qint64)w * h * 4, 0);
		for (int y = 0; y < h; y++)
		{
			const uchar* src = img.constScanLine(y);
			uchar* dst = (uchar*)rgba.data() + (qint64)y * w * 4;
			memcpy(dst, src, w * 4);
		}
		s_texUp(key, w, h, (const uint8_t*)rgba.constData());
		return true;
	}

	// S52c: per-key last-registered state for the registration dedup.
	struct XrRegLast
	{
		IntType sid;
		uint64_t key;
		double ux, uy, uw, uh;
	};
	static std::unordered_map<IntType, XrRegLast> s_regLast;

	// S138b: the page push reads the LIVE D3D11 page texture, not the CPU
	// mirror. The engine's lazy sprite paints (render_update_text/item and
	// friends) update the GPU page texture DIRECTLY - the CPU mirror stays
	// stale (the S56w blank-mirror family), so a mirror push froze the GL
	// page at its pre-paint state: geometry sampling those regions hit
	// alpha=0 texels, discarded, and the background showed through (the
	// red/black patchwork of issue #1). The dll's content-hash dedupe
	// makes an unchanged re-push nearly free; the 64MB readback costs
	// ~2-4% of an export frame.
	// S165: that "~2-4%" assumed ONE push per frame - in fact the
	// registration loop re-pushes on EVERY reg_shape (161/frame), and each
	// push pays a full 64MB CopyToImage GPU readback => the reg phase was
	// 51-54s of the ~55s frame. Gate the push on the page's content
	// signature: TexturePage::Add is the ONLY writer of page->image (the
	// dstBits copy), it bumps page->version and destroys+recreates the GPU
	// texture; no Add = no content change anywhere = the re-push is a pure
	// readback burn. The version signal was introduced at S138 ("the page
	// pixels changed - the bridge must re-push") but never consulted. The
	// signature includes the texture pointer (changes on every Add via
	// deleteAndReset) so a recycled page address cannot alias.
	static bool XrPushPageIfCurrent(TexturePage* page, uint64_t key)
	{
		if (!page)
			return false;
		Texture* tex = page->GetTexture();
		static QHash<uint64_t, QPair<uint64_t, const void*>> sPushedSig;
		const QPair<uint64_t, const void*> sig(page->version, (const void*)tex);
		if (sPushedSig.value(key, qMakePair((uint64_t)0, (const void*)nullptr)) == sig)
			return true; // unchanged content - the dll already holds these pixels
		bool pushed = false;
		if (tex)
		{
			QImage gpu = tex->CopyToImage();
			if (!gpu.isNull())
				pushed = XrUploadQImage(gpu, key);
		}
		if (!pushed)
			pushed = XrUploadQImage(page->image, key); // mirror fallback
		if (pushed)
			sPushedSig.insert(key, sig);
		return pushed;
	}

	// ==== S4: AUTO texture - upload ALL pages + diagnostics ====
	// Every texture page is uploaded once, keyed by the page pointer (unique,
	// stable, no dependency on lazy GL texture creation). The current texture
	// becomes the page holding mc_res.block_sheet_texture (fallback: first
	// uploaded page). Typed member access bypasses dynamic-index uncertainty.
	RealType lib_xr_bridge_auto_tex()
	{
		if (!s_texUp || !s_setTex)
		{
			XrDiag("auto_tex: pfns null");
			return 0;
		}
		int uploaded = 0;
		IntType firstKey = 0;
		const int pageCount = (int)TexturePage::pages.size();
		for (int pi = 0; pi < pageCount; pi++)
		{
			TexturePage* page = TexturePage::pages[pi];
			if (!page || page->image.isNull())
				continue;
			const IntType key = (IntType)(size_t)page;
			if (XrPushPageIfCurrent(page, (uint64_t)key))
				uploaded++;
			if (!firstKey)
				firstKey = key;
		}
		XrDiag("auto_tex: pages=" + std::to_string(pageCount) +
			" uploaded=" + std::to_string(uploaded));

		IntType curKey = firstKey;
		obj_resource* res = ObjTypeOpt(obj_resource, global::mc_res);
		const IntType texSprite = res ? res->block_sheet_texture : 0;
		XrDiag("auto_tex: mc_res=" + std::to_string((IntType)global::mc_res) +
			" block_sheet_texture=" + std::to_string(texSprite));
		if (texSprite > 0)
		{
			const IntType locId = (IntType)sprite_get_texture(texSprite, 0);
			TexturePageLocation* loc = TexturePageLocation::Find(locId);
			XrDiag("auto_tex: locId=" + std::to_string(locId) +
				" loc=" + std::to_string((size_t)loc) +
				" page=" + std::to_string(loc ? (size_t)loc->page : 0));
			if (loc && loc->page)
				curKey = (IntType)(size_t)loc->page;
		}
		XrDiag("auto_tex: curKey=" + std::to_string(curKey));
		s_setTex((uint64_t)curKey);
		return uploaded > 0 ? 1 : 0;
	}

	// ==== S4t: native background (render_world_background) ====
	// Sky clear color, GML 0xBBGGRR. Optional export - no-op on old dlls.
	RealType lib_xr_bridge_set_bg(RealType skyColor)
	{
		if (!s_setBg)
			return 0;
		s_setBg((double)skyColor);
		return 1;
	}

	// Full-screen background image: resolves the GM texture id to its page,
	// uploads it once, and hands the page key + uv rect to the dll. The page
	// is drawn as the first pass of the frame (native render_low order).
	RealType lib_xr_bridge_set_bg_image(RealType texId)
	{
		if (!s_setBgImage || !s_texUp)
			return 0;
		const IntType locId = (IntType)texId;
		TexturePageLocation* loc = TexturePageLocation::Find(locId);
		if (!loc || !loc->page || loc->page->image.isNull())
			return 0;
		const uint64_t key = (uint64_t)(size_t)loc->page;
		XrPushPageIfCurrent(loc->page, key); // S138: version-tracked re-push
		const UvRect& uv = loc->uvRect;
		s_setBgImage((double)key, (double)uv.x, (double)uv.y, (double)uv.w, (double)uv.h);
		return 1;
	}

	// S4v: per-tl alpha (native uBlendColor alpha) applied to the tl's draws.
	// Optional export - no-op on old dlls.
	RealType lib_xr_bridge_set_draw_alpha(RealType a)
	{
		if (!s_setDrawAlpha)
			return 0;
		s_setDrawAlpha((double)a);
		return 1;
	}

	// S29: per-tl blend color (native uBlendColor rgb). Optional export.
	RealType lib_xr_bridge_set_draw_color(RealType color)
	{
		if (!s_setDrawColor)
			return 0;
		s_setDrawColor((double)color);
		return 1;
	}

	// S30: per-tl color mix (uMixColor/uMixPercent). Optional export.
	RealType lib_xr_bridge_set_draw_mix(RealType color, RealType percent)
	{
		if (!s_setDrawMix)
			return 0;
		s_setDrawMix((double)color, (double)percent);
		return 1;
	}

	// S38: per-tl emissive (native uEmissive = value_inherit[EMISSIVE]).
	// Optional export (older dlls ignore it).
	RealType lib_xr_bridge_set_draw_emissive(RealType e)
	{
		if (!s_setDrawEmissive)
			return 0;
		s_setDrawEmissive((double)e);
		return 1;
	}

	// S53c: per-tl draw state in ONE external_call (the 4 separate calls
	// cost ~1500-2500 GML->C++ boundary crossings per frame).
	// S56 COMPAT: exactly 5 args matching the dll's 5-arg export. The glow
	// state goes through the separate 4-arg export below so old exes (which
	// call this with 5 args) and new exes both stay ABI-clean.
	RealType lib_xr_bridge_set_draw_state(RealType alpha, RealType color,
		RealType mixColor, RealType mixPercent, RealType emissive)
	{
		if (s_setDrawState)
		{
			s_setDrawState((double)alpha, (double)color, (double)mixColor,
				(double)mixPercent, (double)emissive);
			return 1;
		}
		// Older dll fallback: the 5 base values via the separate exports.
		if (s_setDrawAlpha) s_setDrawAlpha((double)alpha);
		if (s_setDrawColor) s_setDrawColor((double)color);
		if (s_setDrawMix) s_setDrawMix((double)mixColor, (double)mixPercent);
		if (s_setDrawEmissive) s_setDrawEmissive((double)emissive);
		return 1;
	}

	// S56: the glow state in a separate 4-arg call (optional; no-op on
	// older dlls that lack the export).
	// S77: the item's keyframed scale (the pupil = the vertical sliver).
	RealType lib_xr_bridge_set_item_scale(RealType sx, RealType sy, RealType sz)
	{
		if (s_setItemScale)
		{
			s_setItemScale((double)sx, (double)sy, (double)sz);
			return 1;
		}
		return 0;
	}

	// S83: per-draw color transforms (native uColorsExt block:
	// clamp(col + RGBAdd - RGBSub) then the HSB chain). Optional export.
	RealType lib_xr_bridge_set_draw_colors_ext(RealType rgbAdd, RealType rgbSub,
		RealType hsbAdd, RealType hsbSub, RealType hsbMul)
	{
		if (s_setColorsExt)
		{
			s_setColorsExt((double)rgbAdd, (double)rgbSub,
				(double)hsbAdd, (double)hsbSub, (double)hsbMul);
			return 1;
		}
		return 0;
	}

	// S83: the camera color overlay (render_high_overlay + shader_color_camera):
	// the composed frame mixes toward the camera's MIX_COLOR by MIX_PERCENT.
	// Applied CPU-side at readback. Optional export.
	RealType lib_xr_bridge_set_overlay(RealType color, RealType percent)
	{
		if (s_setOverlay)
		{
			s_setOverlay((double)color, (double)percent);
			return 1;
		}
		return 0;
	}

	// Camera Bloom (native render_high_bloom). The DLL applies it to the final
	// composed frame after object glow. Optional export - older DLLs are a no-op.
	RealType lib_xr_bridge_set_bloom(RealType enabled, RealType threshold,
		RealType intensity, RealType radius, RealType ratio, RealType blendColor,
		RealType bladeAmount, RealType bladeAngle)
	{
		if (s_setBloom)
		{
			s_setBloom((double)enabled, (double)threshold, (double)intensity,
				(double)radius, (double)ratio, (double)blendColor,
				(double)bladeAmount, (double)bladeAngle);
			return 1;
		}
		return 0;
	}

	// Camera chromatic aberration (native shader_ca), between Bloom and Distort.
	RealType lib_xr_bridge_set_ca(RealType enabled, RealType blurAmount,
		RealType distortChannels, RealType redOffset, RealType greenOffset, RealType blueOffset)
	{
		if (s_setCA)
		{
			s_setCA((double)enabled, (double)blurAmount, (double)distortChannels,
				(double)redOffset, (double)greenOffset, (double)blueOffset);
			return 1;
		}
		return 0;
	}

	// Camera lens dirt (native render_high_lens_dirt), after Bloom.
	RealType lib_xr_bridge_set_lens_dirt(RealType enabled, RealType radius,
		RealType intensity, RealType power, RealType texSprite)
	{
		(void)radius;
		if (!s_setLensDirt)
			return 0;
		if (enabled <= 0.0)
		{
			s_setLensDirt(0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 1.0, nullptr);
			return 0;
		}
		const IntType locId = (IntType)sprite_get_texture((IntType)texSprite, 0);
		TexturePageLocation* loc = TexturePageLocation::Find(locId);
		if (!loc || !loc->page || loc->page->image.isNull())
		{
			s_setLensDirt(0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 1.0, nullptr);
			return 0;
		}
		const QImage& img = loc->page->image;
		const UvRect& uv = loc->uvRect;
		s_setLensDirt(1.0, (double)intensity, (double)power, (double)img.width(),
			(double)img.height(), (double)uv.x, (double)uv.y, (double)uv.w, (double)uv.h,
			(const uint8_t*)img.constBits());
		return 1;
	}

	// Camera DOF (native render_high_dof), before Bloom.
	RealType lib_xr_bridge_set_dof(RealType enabled, RealType depth, RealType range,
		RealType fadeSize, RealType blurSize, RealType blurRatio, RealType bias,
		RealType threshold, RealType gain, RealType fringe, RealType angleRed,
		RealType angleGreen, RealType angleBlue, RealType strengthRed,
		RealType strengthGreen, RealType strengthBlue, RealType bladeAmount,
		RealType bladeAngle, RealType nearPlane, RealType farPlane)
	{
		if (s_setDof)
		{
			s_setDof((double)enabled, (double)depth, (double)range, (double)fadeSize,
				(double)blurSize, (double)blurRatio, (double)bias, (double)threshold,
				(double)gain, (double)fringe, (double)angleRed, (double)angleGreen,
				(double)angleBlue, (double)strengthRed, (double)strengthGreen,
				(double)strengthBlue, (double)bladeAmount, (double)bladeAngle,
				(double)nearPlane, (double)farPlane);
			return 1;
		}
		return 0;
	}

	// Camera Distort (native shader_distort), between CA and Color Correction.
	RealType lib_xr_bridge_set_distort(RealType enabled, RealType amount,
		RealType repeatImage, RealType zoomAmount)
	{
		if (s_setDistort)
		{
			s_setDistort((double)enabled, (double)amount,
				(double)repeatImage, (double)zoomAmount);
			return 1;
		}
		return 0;
	}

	// Camera Color Correction (native shader_color_correction), before Grain.
	RealType lib_xr_bridge_set_cc(RealType enabled, RealType contrast,
		RealType brightness, RealType saturation, RealType vibrance, RealType colorBurn)
	{
		if (s_setCC)
		{
			s_setCC((double)enabled, (double)contrast, (double)brightness,
				(double)saturation, (double)vibrance, (double)colorBurn);
			return 1;
		}
		return 0;
	}

	// Camera Grain + Vignette (native render_high_grain/render_high_vignette).
	// Applied after Bloom at final output resolution. Optional in older DLLs.
	RealType lib_xr_bridge_set_grain_vignette(RealType grainEnabled,
		RealType grainStrength, RealType grainSaturation, RealType grainSize,
		RealType grainTime, RealType vignetteEnabled, RealType vignetteRadius,
		RealType vignetteSoftness, RealType vignetteStrength, RealType vignetteColor)
	{
		if (s_setGrainVignette)
		{
			s_setGrainVignette((double)grainEnabled, (double)grainStrength,
				(double)grainSaturation, (double)grainSize, (double)grainTime,
				(double)vignetteEnabled, (double)vignetteRadius,
				(double)vignetteSoftness, (double)vignetteStrength, (double)vignetteColor);
			return 1;
		}
		return 0;
	}

	// S83b: the per-object culling flag (native render_set_culling(!backfaces)).
	// cull=1: enable back-face culling (bridge winding: cull FRONT);
	// cull=0: no culling (double-sided objects). Optional export.
	RealType lib_xr_bridge_set_draw_cull(RealType cull)
	{
		if (s_setDrawCull)
		{
			s_setDrawCull((double)cull);
			return 1;
		}
		return 0;
	}

	// S100: per-draw blend factors in GM bm_* units (native gpu_set_blendmode
	// parity). Optional export - absent in older xr_bridge.dll builds.
	RealType lib_xr_bridge_set_draw_blend(RealType src, RealType dst)
	{
		if (s_setDrawBlend)
		{
			s_setDrawBlend((double)src, (double)dst);
			return 1;
		}
		return 0;
	}
	RealType lib_xr_bridge_set_draw_state_glow(RealType glow, RealType onlyGlow,
		RealType glowTex, RealType glowColor)
	{
		if (s_setDrawStateGlow)
		{
			s_setDrawStateGlow((double)glow, (double)onlyGlow,
				(double)glowTex, (double)glowColor);
			return 1;
		}
		return 0;
	}

	// S36: scene lights + camera post, read DIRECTLY from the engine globals
	// (app_update_animate fills background_light_data every frame; light 0 =
	// the sun, lights 1+ = point/spot lights). Optional export.
	RealType lib_xr_bridge_set_lights_app()
	{
		if (!s_lights)
			return 0;
		if (global::_app == nullptr)
			return 0;
		const IntType amount = global::_app->background_light_amount;
		const IntType floats = amount * 8;
		double data[64 * 8];
		for (IntType i = 0; i < floats && i < 64 * 8; i++)
			data[i] = (double)global::_app->background_light_data[i];
		const VecType sun = global::_app->background_sun_direction;
		const IntType amb = (IntType)global::_app->background_ambient_color_final;
		double tonemapper = 0, exposure = 1, gamma = 1;
		tonemapper = (double)global::render_tonemapper;
		exposure = (double)global::render_exposure;
		gamma = (double)global::render_gamma;
		s_lights((int)amount, data,
			(double)sun.x, (double)sun.y, (double)sun.z,
			(double)amb, tonemapper, exposure, gamma);
		return 1;
	}
	// ==== S4b: per-shape / per-item texture registry ====
	// Resolves a sprite to its texture and registers it under a GML-side
	// key (a shape instance id for BODYPART shapes, a tl id otherwise).
	// Paged sprites bind their page + the sprite's uvRect (vbuffer UVs are
	// sprite-relative 0-1 and the DLL bakes the rect per draw, replicating
	// the native shader's _uVvRect transform); standalone sprites (model
	// skins, useTexturePage off) bind their own texture with an identity
	// rect (UVs are 0-1 sprite-relative, matching MI's raw vTexCoord
	// shader sampling). Reads the sprite's frame pageLoc directly,
	// bypassing TexturePageLocation::Find (its idMap can go stale).
	RealType lib_xr_bridge_reg_shape(RealType shapeId, RealType spriteId)
	{
		if (!s_texUp || !s_regTex)
			return 0;
		const IntType sid = (IntType)spriteId;
		if (sid <= 0)
			return 0;
		Sprite* spr = FindSprite(sid);
		if (!spr || spr->frames.isEmpty())
			return 0;
		Sprite::Frame* fr = spr->frames[0];
		uint64_t key = 0;
			// XR1PROBE: reg_shape resolution log (env XR_TEXBIND_LOG=1).
			{
				static int sXr1On = -1;
				if (sXr1On < 0)
				{
					const char* e = getenv("XR_TEXBIND_LOG");
					sXr1On = (e && e[0] == '1') ? 1 : 0;
				}
				if (sXr1On == 1)
				{
					static QFile sFile;
					static bool sOpen = false;
					if (!sOpen)
					{
						QString spfx = environment_get_variable("XR_BRIDGE");
						QString dir = spfx;
						if (dir == "-1" || dir.isEmpty())
							dir = environment_get_variable("XR_NATIVE_SHAPE_DIR");
						if (!dir.isEmpty() && dir != "-1")
						{
							sFile.setFileName(dir + "_reglog.txt");
							sOpen = sFile.open(QIODevice::Append | QIODevice::Text);
						}
						else
							sOpen = true;
					}
					if (sFile.isOpen())
					{
						QTextStream ts(&sFile);
						ts << "REG shapeId=" << (qint64)shapeId << " spriteId=" << (qint64)spriteId
							<< " found=" << (spr ? 1 : 0)
							<< " imgNull=" << (fr->image.isNull() ? 1 : 0)
							<< " pageLoc=" << (fr->pageLoc ? 1 : 0);
						if (fr->pageLoc)
							ts << " plId=" << fr->pageLoc->id
								<< " rect=(" << fr->pageLoc->uvRect.x << "," << fr->pageLoc->uvRect.y << "," << fr->pageLoc->uvRect.w << "," << fr->pageLoc->uvRect.h << ")";
						ts << "\n";
						sFile.flush();
					}
				}
			}
		double ux = 0, uy = 0, uw = 1, uh = 1;
		// S134: PREFER the sprite's own image over the texture-page mirror.
		// The integration's page mirrors come back black/blank per session
		// (the S56w blank-mirror family): at f1464 the default-skin sprite's
		// page region (3325,1903) 64x64 was OPAQUE BLACK in both page dumps,
		// so the floor/model shapes sampling it rendered pure black (issue
		// #1). A standalone upload + identity rect is functionally
		// equivalent - mesh UVs are sprite-relative 0-1 and final = raw -
		// and always samples the real pixels. The page path remains only as
		// the fallback for sprites without their own image.
		if (!fr->image.isNull())
		{
			key = (uint64_t)(IntType)sid;
			// S56 FIX: standalone sprites must re-upload on EVERY registration.
			// MI paints some sprite images lazily (the eye pupil sheet is blank
			// at first registration and gets painted later); the old once-only
			// s_uploadedTex gate kept the first BLANK upload forever, so those
			// draws sampled an all-transparent texture (the green pupil was
			// invisible). The dll's S42 content-hash dedup makes an unchanged
			// re-upload nearly free (hash check only).
			XrUploadQImage(fr->image, key);
		}
		else if (fr->pageLoc && fr->pageLoc->page)
		{
			key = (uint64_t)(size_t)fr->pageLoc->page;
			// S136diag: dump the page mirror AND the live D3D11 page
			// texture side by side, to prove whether the mirror is the
			// stale copy (issue #1 root cause). Fired on the first
			// reg_shape hit per page (auto_tex bypasses reg_shape, so the
			// s_uploadedTex gate would never let this fire otherwise).
			static int sPageProbe = -1;
			static std::set<uint64_t> sProbedPages;
			if (sPageProbe < 0)
			{
				char envBuf[8] = {};
				GetEnvironmentVariableA("XR_PAGE_DUMP", envBuf, sizeof(envBuf));
				sPageProbe = (QString(envBuf) == "1") ? 1 : 0;
			}
			if (sPageProbe == 1 && !sProbedPages.count(key) && fr->pageLoc->page->GetTexture())
			{
				sProbedPages.insert(key);
				QString base = "pageprobe_" + QString::number((int)sProbedPages.size());
				fr->pageLoc->page->image.save(base + "_mirror.png");
				QImage dx = fr->pageLoc->page->GetTexture()->CopyToImage();
				dx.save(base + "_dx11.png");
				XrDiag("pageprobe: " + std::to_string(key) + " mirror " +
					std::to_string(fr->pageLoc->page->image.width()) + "x" +
					std::to_string(fr->pageLoc->page->image.height()) +
					", dx11 " + std::to_string(dx.width()) + "x" +
					std::to_string(dx.height()));
			}
			XrPushPageIfCurrent(fr->pageLoc->page, key); // S138: version-tracked re-push
			// S4b: vbuffer UVs are sprite-relative 0-1; pass the sprite's
			// page uvRect so the DLL can map them onto the atlas (the old
			// "page-relative UVs" assumption was wrong).
			const UvRect& uv = fr->pageLoc->uvRect;
			ux = (double)uv.x; uy = (double)uv.y;
			uw = (double)uv.w; uh = (double)uv.h;
			// XR1VFLIP REVERTED: the page DUMPS were V-flipped themselves
			// (SaveBmp's stale S53b row assumption flipped every BMP incl the
			// page dumps) - the skin was ALWAYS at the uvRect position and
			// the dll sampled it correctly. The flip made the dll sample
			// the mirror region. S137c fixes the dump orientation instead.
		}
		if (!key)
			return 0;
		// S52c: registration dedup - skip the whole call when the sprite id,
		// resolved page pointer and uvRect are all unchanged for this key
		// (the per-frame GML registration loop re-resolves everything; the
		// dll registry already holds the mapping, so an unchanged frame is a
		// pure no-op). Page-pointer aware: a page reshuffle re-registers.
		{
			XrRegLast& last = s_regLast[(IntType)shapeId];
			if (last.sid == sid && last.key == key &&
				last.ux == ux && last.uy == uy && last.uw == uw && last.uh == uh)
				return 1;
			last.sid = sid; last.key = key;
			last.ux = ux; last.uy = uy; last.uw = uw; last.uh = uh;
		}
		if (s_regTex2)
			s_regTex2((uint64_t)(IntType)shapeId, key, ux, uy, uw, uh);
		else
			s_regTex((uint64_t)(IntType)shapeId, key);
		return 1;
	}

	// S29: reg_shape variant that ALWAYS re-uploads the texture. MI
	// re-renders changing text into the SAME sprite/texture; the uploaded-set
	// dedup in lib_xr_bridge_reg_shape kept the first render forever (the
	// 15-18s credits never changed). Text textures are small.
	RealType lib_xr_bridge_reg_shape_force(RealType shapeId, RealType spriteId)
	{
		if (!s_texUp || !s_regTex)
			return 0;
		const IntType sid = (IntType)spriteId;
		if (sid <= 0)
			return 0;
		Sprite* spr = FindSprite(sid);
		if (!spr || spr->frames.isEmpty())
			return 0;
		Sprite::Frame* fr = spr->frames[0];
		uint64_t key = 0;
		double ux = 0, uy = 0, uw = 1, uh = 1;
		// S134: prefer the sprite's own image (see reg_shape).
		if (!fr->image.isNull())
		{
			key = (uint64_t)(IntType)sid;
			XrUploadQImage(fr->image, key);
		}
		else if (fr->pageLoc && fr->pageLoc->page)
		{
			key = (uint64_t)(size_t)fr->pageLoc->page;
			// XR1GPU: the page IMAGE can be blacked at slots the lazy
			// painter cleared without repainting - the skin slot reads
			// #000000/#080807 in both page dumps of the marker-1464 run
			// while native keeps rendering the skin. Native samples the
			// page's live TEXTURE (uploaded once, never refreshed from the
			// blacked image), so the GPU content is the ground truth the
			// dll must see. Read back from the GPU when the texture exists;
			// fall back to the image otherwise.
			Texture* pageTex = fr->pageLoc->page->texture;
			QImage pageImg;
			if (pageTex)
			{
				// Cache per d3dSRVId (monotonic, never reused - no ABA).
				// A page texture's D3D content never changes after its
				// constructor uploads it, so one readback per lifetime.
				static QHash<IntType, QImage> sGpuPageCache;
				pageImg = sGpuPageCache.value(pageTex->d3dSRVId);
				if (pageImg.isNull())
				{
					pageImg = pageTex->CopyToImage();
					if (!pageImg.isNull())
						sGpuPageCache[pageTex->d3dSRVId] = pageImg;
				}
			}
			if (pageImg.isNull())
				pageImg = fr->pageLoc->page->image;
			XrUploadQImage(pageImg, key);
			const UvRect& uv = fr->pageLoc->uvRect;
			ux = (double)uv.x; uy = (double)uv.y;
			uw = (double)uv.w; uh = (double)uv.h;
			// XR1VFLIP REVERTED: the page DUMPS were V-flipped themselves
			// (SaveBmp's stale S53b row assumption flipped every BMP incl the
			// page dumps) - the skin was ALWAYS at the uvRect position and
			// the dll sampled it correctly. The flip made the dll sample
			// the mirror region. S137c fixes the dump orientation instead.
		}
		if (!key)
			return 0;
		if (s_regTex2)
			s_regTex2((uint64_t)(IntType)shapeId, key, ux, uy, uw, uh);
		else
			s_regTex((uint64_t)(IntType)shapeId, key);
		return 1;
	}

	// S183c: register a shape texture for PAGE-RELATIVE vbuffer UVs. The
	// BODYPART vbuffer UVs are page-absolute for paged skins (the dll's S4b
	// note: "page-relative for paged skins"; S163: "the main character's
	// paged skin has the identity rect" = the WORKING configuration). The
	// reg_shape paged path registers rect = the sprite's page slot rect,
	// which DOUBLE-transforms page-absolute UVs into the slot (the S130-era
	// "double transform into empty atlas regions" = the whole-image/white
	// look). This variant binds the PAGE with an IDENTITY rect. Standalone
	// sprites (own image) fall through to the proven standalone path.
	RealType lib_xr_bridge_reg_shape_pageid(RealType shapeId, RealType spriteId)
	{
		if (!s_texUp || !s_regTex)
			return 0;
		const IntType sid = (IntType)spriteId;
		if (sid <= 0)
			return 0;
		Sprite* spr = FindSprite(sid);
		if (!spr || spr->frames.isEmpty())
			return 0;
		Sprite::Frame* fr = spr->frames[0];
		uint64_t key = 0;
		if (!fr->image.isNull())
		{
			// Standalone: own pixels, identity rect (the reg_shape path).
			key = (uint64_t)(IntType)sid;
			XrUploadQImage(fr->image, key);
		}
		else if (fr->pageLoc && fr->pageLoc->page)
		{
			// Paged: upload the PAGE, identity rect - the vbuffer UVs are
			// already page-absolute.
			key = (uint64_t)(size_t)fr->pageLoc->page;
			XrPushPageIfCurrent(fr->pageLoc->page, key);
		}
		if (!key)
			return 0;
		if (s_regTex2)
			s_regTex2((uint64_t)(IntType)shapeId, key, 0.0, 0.0, 1.0, 1.0);
		else
			s_regTex((uint64_t)(IntType)shapeId, key);
		return 1;
	}

	// XR1FIX: register a TEXTURE id the way native's Shader::SubmitTexture
	// resolves it. model_texture_map stores texture_create_square results;
	// native binds such ids as RAW D3D SRV ids with identity UVs
	// (TexturePageLocation::Find misses: pageLoc ids start at 1e6). The old
	// path fed the same number to FindSprite (the ASSET-id space) and hit an
	// unrelated paged sprite whose page region is transparent black - the
	// giant character's limbs alpha-discarded to the black background
	// (issue #1's black spot at m1464).
		RealType lib_xr_bridge_reg_texture(RealType shapeId, RealType textureId)
	{
		// XR1TEX: full-path diagnostic log (env XR_TEXBIND_LOG=1). The
		// composite registrations never landed in the dll's s_itemTex
		// (set_tex_for misses -> white fallback) - this settles WHICH bail
		// point eats them. Own file (_texreg3.txt): native's BIND probe
		// holds _texbind.txt open and a second opener on the same path
		// loses (the 04b6209f run: exe-side probes silently wrote nothing).
		#define XR1TEX_LOG(msg) \
		{ \
			static QFile xr1tFile; \
			static bool xr1tOpen = false; \
			if (!xr1tOpen) \
			{ \
				QString spfx = environment_get_variable("XR_BRIDGE"); \
				QString dir = spfx; \
				if (dir == "-1" || dir.isEmpty()) \
					dir = environment_get_variable("XR_NATIVE_SHAPE_DIR"); \
				if (!dir.isEmpty() && dir != "-1") \
				{ \
					xr1tFile.setFileName(dir + "_texreg3.txt"); \
					xr1tOpen = xr1tFile.open(QIODevice::Append | QIODevice::Text); \
				} \
				else \
					xr1tOpen = true; \
			} \
			if (xr1tFile.isOpen()) \
			{ \
				QTextStream ts(&xr1tFile); \
				ts << "TEXREG shape=" << (qint64)(IntType)shapeId << " tid=" << (qint64)(IntType)textureId << " " << msg << "\n"; \
				xr1tFile.flush(); \
			} \
		}

		// XR1TEX: counter and log init MUST be first, so ANY bail path can log
		static int xr1tCalls = 0;
		const bool xr1tLog = ++xr1tCalls <= 120;
		if (xr1tLog) XR1TEX_LOG("enter");
		if (!s_texUp || !s_regTex)
		{
			if (xr1tLog) XR1TEX_LOG("bail: texUp/regTex null");
			return 0;
		}
		const IntType tid = (IntType)textureId;

		// XR1SURF: native's render_set_texture resolves SURFACE ids FIRST
		// (surface_exists -> surface_get_texture -> the FrameBuffer's color
		// texture). model_part_shape_tex holds exactly such ids for skinned
		// models: the skin loads through a conversion surface and its id is
		// a SURFACE asset id, not a texture id - the map lookup on the raw
		// value always missed (41/41 bails, 0 OK in every run so far) and
		// id 21652 never appeared once in native's 341k bind stream. Read
		// the surface's pixels directly (S135diag's D3D readback path).
		if (Surface* surf = FindSurface(tid))
		{
			QImage simg = surf->ToImage();
			if (xr1tLog) XR1TEX_LOG(QString("SURFACE %1x%2 null=%3").arg(simg.width()).arg(simg.height()).arg(simg.isNull() ? 1 : 0));
			if (!simg.isNull())
			{
				const uint64_t skey = (uint64_t)tid;
				XrUploadQImage(simg, skey);
				if (s_regTex2)
					s_regTex2((uint64_t)(IntType)shapeId, skey, 0.0, 0.0, 1.0, 1.0);
				else
					s_regTex((uint64_t)(IntType)shapeId, skey);
				return 1;
			}
			// Surface present but readback failed: fall through to the
			// texture-id paths below rather than dropping the shape.
		}

		if (tid <= 0)
		{
			if (xr1tLog) XR1TEX_LOG("bail: tid<=0");
			return 0;
		}

	// XR1SPR REVERTED: the RUTR-built texture array contains TEXTURE ids
	// (texture_create_square results), NOT sprite ids. The old delegation
	// to reg_shape sampled the page skin slot which is BLACK. The map
	// lookup below resolves the texture id to its standalone D3D texture.

		// XR1FIX2: tid is the d3dSRVId (returned by Texture::GetId()).
		// Resolve it EXACTLY like native Shader::SubmitTexture - through the
		// static Texture::d3dIdSRVMap (Shader.cpp:728 is the native authority;
		// the map is populated for every Texture and FrameBuffer surface in
		// this module). The previous Sprite-frame iteration missed standalone
		// textures (texture_create_square skins: 53/53 calls bailed, 0 OK in
		// the d111cba7 run) because such textures are never attached to a
		// Sprite - the map lookup is the fix.
		ID3D11ShaderResourceView* srv = Texture::d3dIdSRVMap.value(tid, nullptr);
		// XR1ID: identify what tid REALLY is. Native's render_set_texture
		// resolves: surface_exists -> sprite_exists (Asset::Find: id<10000 =
		// subAsset map, else assets[id-10000]) -> else bind 0. Log every
		// candidate resolution of tid so the true id space is settled by
		// data, not theory.
		if (xr1tLog)
		{
			Sprite* sprId = FindSprite(tid);
			bool isPl = (TexturePageLocation::Find(tid) != nullptr);
			if (sprId)
			{
				Sprite::Frame* fr = sprId->frames.isEmpty() ? nullptr : sprId->frames[0];
				XR1TEX_LOG(QString("ID spr FOUND size=%1x%2 frames=%3 imgNull=%4 pageLoc=%5 tex=%6")
					.arg(sprId->size.width()).arg(sprId->size.height())
					.arg(sprId->frames.size())
					.arg(fr ? (fr->image.isNull() ? 1 : 0) : -1)
					.arg(fr && fr->pageLoc ? 1 : 0)
					.arg(fr ? fr->GetTexture() : -1));
			}
			else
				XR1TEX_LOG(QString("ID spr MISS isPageLoc=%1").arg(isPl ? 1 : 0));
		}
		if (!srv)
		{
			// Fallback: non-paged Sprite frames own their own Texture.
			for (Sprite* spr : Sprite::allSprites)
			{
				for (Sprite::Frame* fr : spr->frames)
				{
					if (fr->texture && fr->texture->d3dSRVId == tid)
					{
						srv = fr->texture->d3dSRV;
						break;
					}
				}
				if (srv) break;
			}
		}
		if (!srv)
		{
			if (xr1tLog) XR1TEX_LOG("bail: SRV not in d3dIdSRVMap");
			return 0;
		}

		QImage img;
		{
			// Use the live SRV from the Texture object
			ID3D11ShaderResourceView* srv_local = srv;
			ID3D11Resource* res = nullptr;
			ID3D11Texture2D* tex2d = nullptr;
			if (srv_local)
				srv_local->GetResource(&res);
			if (res)
			{
				res->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&tex2d);
				res->Release();
			}
			if (!srv_local || !res || !tex2d)
			{
				if (xr1tLog) XR1TEX_LOG(QString("bail: srv=%1 res=%2 tex2d=%3").arg(srv ? 1 : 0).arg(res ? 1 : 0).arg(tex2d ? 1 : 0));
			}
			if (tex2d)
			{
				D3D11_TEXTURE2D_DESC desc = {};
				tex2d->GetDesc(&desc);
				D3D11_TEXTURE2D_DESC stageDesc = desc;
				stageDesc.MipLevels = 1;
				stageDesc.Usage = D3D11_USAGE_STAGING;
				stageDesc.BindFlags = 0;
				stageDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
				stageDesc.MiscFlags = 0;
				ID3D11Texture2D* stagingTex = nullptr;
				HRESULT hrC = D3DDevice->CreateTexture2D(&stageDesc, nullptr, &stagingTex);
				if (SUCCEEDED(hrC) && stagingTex)
				{
					D3D11_BOX box = {};
					box.right = desc.Width;
					box.bottom = desc.Height;
					box.back = 1; // 2D copy: back MUST be >= 1 or the copy no-ops
					D3DContext->CopySubresourceRegion(stagingTex, 0, 0, 0, 0, tex2d, 0, &box);
					D3D11_MAPPED_SUBRESOURCE mapped = {};
					HRESULT hrM = D3DContext->Map(stagingTex, 0, D3D11_MAP_READ, 0, &mapped);
					if (SUCCEEDED(hrM))
					{
						img = QImage((int)desc.Width, (int)desc.Height, QImage::Format_RGBA8888);
						const int rowBytes = (int)desc.Width * 4;
						for (int y = 0; y < (int)desc.Height; y++)
							memcpy(img.bits() + y * rowBytes, (const uchar*)mapped.pData + y * mapped.RowPitch, rowBytes);
						D3DContext->Unmap(stagingTex, 0);
					}
					else if (xr1tLog) XR1TEX_LOG(QString("bail: Map hr=0x%1").arg((quint32)hrM, 8, 16, QChar('0')));
					stagingTex->Release();
				}
				else if (xr1tLog) XR1TEX_LOG(QString("bail: CreateTexture2D hr=0x%1 %2x%3").arg((quint32)hrC, 8, 16, QChar('0')).arg(desc.Width).arg(desc.Height));
				tex2d->Release();
			}
		}
		if (img.isNull())
		{
			if (xr1tLog) XR1TEX_LOG("bail: img null");
			return 0; // no such texture: the draw white-falls-back like native's untextured default
		}
		if (xr1tLog) XR1TEX_LOG(QString("OK img=%1x%2").arg(img.width()).arg(img.height()));

		// Standalone upload under the texture id, identity rect - the same
		// texture + UVs native binds for this draw. The dll's content-hash
		// dedupe makes the per-frame re-upload nearly free.
		const uint64_t key = (uint64_t)tid;
		XrUploadQImage(img, key);
		if (s_regTex2)
			s_regTex2((uint64_t)(IntType)shapeId, key, 0.0, 0.0, 1.0, 1.0);
		else
			s_regTex((uint64_t)(IntType)shapeId, key);
		return 1;
	}
RealType lib_xr_bridge_reg_png(RealType shapeId, StringType filename, RealType ux, RealType uy, RealType uw, RealType uh)
	{
		if (!s_texUp || !s_regTex2)
			return 0;
		QImage img((QString)filename);
		if (img.isNull())
			return 0;
		if (img.format() != QImage::Format_RGBA8888)
			img = img.convertToFormat(QImage::Format_RGBA8888);
		// Stable content key: FNV-1a of the path (stable across frames, so
		// the dll-side dedup sees the same key every registration).
		const std::string pathStr = ((QString)filename).toStdString();
		uint64_t key = 1469598103934665603ULL;
		for (char ch : pathStr)
		{
			key ^= (uint64_t)(uint8_t)ch;
			key *= 1099511628211ULL;
		}
		XrUploadQImage(img, key);
		s_regTex2((uint64_t)(IntType)shapeId, key, (double)ux, (double)uy, (double)uw, (double)uh);
		return 1;
	}
	// S30: register a GM TEXTURE id (not a sprite!). MI's text lives in
	// texture_surface(surf) results - texture ids, freshly created on every
	// text change (the old one is texture_free'd). FindSprite() on a texture
	// id resolves garbage, which is why the bridge text never updated.
	// Always re-uploads (text regenerates).
	RealType lib_xr_bridge_reg_tex_force(RealType keyId, RealType texId)
	{
		if (!s_texUp || !s_regTex)
			return 0;
		const IntType locId = (IntType)texId;
		TexturePageLocation* loc = TexturePageLocation::Find(locId);
		if (!loc || !loc->page || loc->page->image.isNull())
			return 0;
		const uint64_t key = (uint64_t)(size_t)loc->page;
		XrUploadQImage(loc->page->image, key);
		const UvRect& uv = loc->uvRect;
		if (s_regTex2)
			s_regTex2((uint64_t)(IntType)keyId, key, (double)uv.x, (double)uv.y, (double)uv.w, (double)uv.h);
		else
			s_regTex((uint64_t)(IntType)keyId, key);
		return 1;
	}
	// S4: per-frame texture lookup by tl id (DLL-side registry).
	RealType lib_xr_bridge_set_tex_for(RealType tlId)
	{
		if (!s_setTexFor)
			return 0;
		s_setTexFor((uint64_t)(IntType)tlId);
		return 1;
	}

	// S4j DIAG: matrix value dump, recorded only at diag frame 900.
	// tag: 0=tl identity, 1/2=tl.matrix_render halves, 3/4=shape.matrix halves,
	//      5/6=composed rendermatrix halves, 7=shape flags.
	// Read-only: writes one line to the loader diag log.
	RealType lib_xr_bridge_diag_m(RealType tag, RealType idx,
		RealType v0, RealType v1, RealType v2, RealType v3,
		RealType v4, RealType v5, RealType v6, RealType v7)
	{
		// XRDEFB: the old frame-900 gate never fired in marker runs (bridge
		// frame index stays < 100 there). Occurrence cap instead.
		static int sDiagMCalls = 0;
		if (sDiagMCalls++ >= 120)
			return 0;
		XrDiag("mdiag tag=" + std::to_string((IntType)tag) +
			" idx=" + std::to_string((IntType)idx) +
			" [" + std::to_string((double)v0) + ", " + std::to_string((double)v1) +
			", " + std::to_string((double)v2) + ", " + std::to_string((double)v3) +
			", " + std::to_string((double)v4) + ", " + std::to_string((double)v5) +
			", " + std::to_string((double)v6) + ", " + std::to_string((double)v7) + "]");
		return 1;
	}
	// S4c DIAG: per-shape vbuffer state, recorded only at diag frame 900.
	// Called from xr_bridge_frame's registration loop for every BODYPART
	// shape every frame; state: 0=not in vbuffer map, 1=null, 2=empty, 3=ok.
	// Read-only: resolves the vbuffer for vertex/index counts, changes nothing.
	RealType lib_xr_bridge_diag_shape(RealType tlId, RealType shapeIdx, RealType vbId, RealType state)
	{
		// XRDEFB: frame-900 gate -> occurrence cap (marker runs never reach
		// frame 900; the 4/36 mesh-instability hunt needs per-frame data).
		static int sDiagSCalls = 0;
		if (sDiagSCalls++ >= 600)
			return 0;
		int verts = -1, idxs = -1, meshes = -1;
		IntType vbi = (IntType)vbId;
		if (vbi > 0)
		{
			VertexBuffer* vb = FindVertexBuffer(vbi);
			if (vb)
			{
				meshes = (int)vb->meshes.size();
				verts = 0; idxs = 0;
				for (const Mesh<>* m : vb->meshes)
					if (m) { verts += m->numVertices; idxs += m->numIndices; }
			}
			else meshes = -2; // id present but lookup failed
		}
		XrDiag("shape tl=" + std::to_string((IntType)tlId) +
			" idx=" + std::to_string((IntType)shapeIdx) +
			" vb=" + std::to_string(vbi) +
			" state=" + std::to_string((IntType)state) +
			" meshes=" + std::to_string(meshes) +
			" verts=" + std::to_string(verts) +
			" indices=" + std::to_string(idxs));
		return 1;
	}
}
