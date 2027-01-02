// XrBridgeFrame.cpp - the bridge frame logic, promoted to hand-maintained C++.
// Spec: GmProject/scripts/xr_bridge_frame/xr_bridge_frame.gml @ git HEAD
// (the .gml was deleted from the working tree; recover the spec via
// `git show HEAD:GmProject/scripts/xr_bridge_frame/xr_bridge_frame.gml`).
//
// Fixes vs the broken CppGen-extracted WIP (the CI C2065/C2146 cascade):
//  1. The bridge statics moved to FILE scope - they used to be declared
//     inside the (!is_cpp()) early-return branch, i.e. nonexistent on the
//     C++ path (undeclared s_bridgeReady/s_gmlFrame at CI).
//  2. The camera block reconstructed (CppGen dropped the if-header and the
//     `cm` declaration - trap #1 silent drop).
//  3. Per-tl draw state (set_draw_state/set_draw_state_glow) restored -
//     the WIP only set it inside the bodypart shape loop, so BLOCK/ITEM/
//     TEXT/shape draws inherited the previous tl's tint/alpha.
//  4. Visibility culling restored (vis/alpha/hq-lq/hide/glow-only) - the
//     WIP dropped all five culls (hidden tls rendered as ribbons/bars).
//  5. S77 set_item_scale call REMOVED - the item keyframe scale flows
//     through matrix_render again (matrix_build T*R*S fix); the dll-side
//     side channel is gone (double-apply + wrong frame + cross-draw leak).
//  6. Shape-TL matrix restore is a REPLACEMENT (rm = stm) per the GML,
//     not an extra matrix_multiply(sm, stm).
//  7. register_textures + helpers ported in full (the item sheet PNG
//     registration is what textures the pupils at all).
// The C++ hook that calls xr_bridge_frame() lives in
// Generated/Gml_Scripts_30.cpp (export_update)
// (export_update) - re-insert it there after any full CppGen run.
#include "Generated/Scripts.hpp"
#include "AppHandler.hpp"
#include "AppWindow.hpp"
#include "Asset/VertexBuffer.hpp"
#include "Render/Texture.hpp"
#include <QTimer>
#include <QImage>
#include <fstream>
#include <iomanip>
#include <map>

// S86b: window closed during a bridge export (X button / taskkill).
// AppWindow::closeEvent defers to this flag; the next frame hook runs
// the NORMAL export_done_movie path so the mp4 keeps its trailer, then
// re-closes the window. A hard kill (TerminateProcess) can't run code
// and stays unfixable - use taskkill without /F or the X button.
static bool s_xrCloseFinalize = false;
void XrBridgeRequestCloseFinalize()
{
s_xrCloseFinalize = true;
}

namespace CppProject
{
	// S77: bridge state as FILE statics (the app fields were dropped by
	// CppGen when xr_bridge_frame.gml was deleted).
	static bool s_bridgeReady = false;
	static int s_gmlFrame = 0;
	// S53d: per-section timing accumulators (GML globals xr_prof_*).
	static RealType s_profN = 0, s_profText = 0, s_profReg = 0, s_profDraw = 0, s_profEnd = 0;


	// Forward decls (defined below the frame function).
	static MatrixType xr_bridge_shape_matrix_at(const VarType& tl, const VarType& sid, const VarType& si);
	static bool xr_bridge_shape_tl_matrix(const VarType& sid, MatrixType& out);
	static ArrType xr_bridge_shape_flags_at(const VarType& tl, const VarType& sid, const VarType& si);
	static void xr_bridge_register_textures(ScopeAny self);
	static void XrBridgeDrawGround();

	// S133: file-scope externs for the ground pass (the same dll exports
	// xr_bridge_frame declares locally).
	extern RealType lib_xr_bridge_reg_shape(RealType shapeId, RealType spriteId);
	extern RealType lib_xr_bridge_reg_texture(RealType shapeId, RealType textureId);
	extern RealType lib_xr_bridge_set_draw_state(RealType alpha, RealType color, RealType mixColor, RealType mixPercent, RealType emissive);
	extern RealType lib_xr_bridge_set_draw_colors_ext(RealType rgbAdd, RealType rgbSub, RealType hsbAdd, RealType hsbSub, RealType hsbMul);
	extern RealType lib_xr_bridge_set_draw_state_glow(RealType glow, RealType onlyGlow, RealType glowTex, RealType glowColor);
	extern RealType lib_xr_bridge_set_draw_cull(RealType cull);
	extern RealType lib_xr_bridge_set_tex_for(RealType tlId);
	extern RealType lib_xr_bridge_draw_vbuffer(RealType vbufferId, RealType tint, RealType isShape);

	// ==== S133: the native ground pass (render_world_ground) ====
	// The bridge never drew the GROUND plane: native renders
	// background_ground_vbuffer (camera-snapped 16-block offset, grass
	// blend tint, ground texture) between the depth<0 and depth>=0 tls.
	// Missing it left the floor as the black clear color in every export
	// where no mesh covered the ground (issue #1).
	static void XrBridgeDrawGround()
	{
		VarType show = global::_app->background_ground_show;
		if (is_undefined(show) || show == null_ || !(show > IntType(0)))
			return;
		// Current ground texture (animated grounds - water - pick the frame).
		IntType gtex = IntType(0);
		if (global::_app->background_ground_ani)
		{
			ArrType ani = global::_app->background_ground_ani_texture;
			RealType frame = block_texture_get_frame();
			if (frame >= RealType(0) && frame < ani.Size())
				gtex = ani[frame];
		}
		else
			gtex = global::_app->background_ground_texture;
		if (gtex <= IntType(0) || !sprite_exists(gtex))
			return;
		VarType gvbuf = global::_app->background_ground_vbuffer;
		if (gvbuf == null_ || is_undefined(gvbuf) || vbuffer_is_empty(gvbuf))
			return;
		// Fixed registry key: below the composite families (raw tl ids are
		// ~25k+, -(tl*2^23+sid) <= -8.4e6, -(tl*16+k) <= -4e5) and positive
		// keys are instance ids - -777777777 cannot collide.
		const IntType groundKey = -IntType(777777777);
		lib_xr_bridge_reg_shape(groundKey, gtex);
		// Camera-snapped 16-block offset, native truncation semantics.
		RealType xo = RealType((IntType)(global::cam_from.Real(X_) / IntType(16))) * IntType(16);
		RealType yo = RealType((IntType)(global::cam_from.Real(Y_) / IntType(16))) * IntType(16);
		// Grass/foliage blend tint (native uBlendColor = block_texture_get_blend).
		VarType blend = block_texture_get_blend(global::_app->background_ground_name, global::_app->background_ground_tex);
		// Neutral draw state (the state persists from the previous tl).
		lib_xr_bridge_set_draw_state(RealType(1), c_white, IntType(0), RealType(0), RealType(0));
		lib_xr_bridge_set_draw_colors_ext(IntType(0), IntType(0), IntType(0), IntType(0), c_white);
		lib_xr_bridge_set_draw_state_glow(RealType(0), RealType(0), IntType(0), IntType(0));
		lib_xr_bridge_set_draw_cull(IntType(2));
		MatrixType gm = matrix_build(xo, yo, RealType(0), RealType(0), RealType(0), RealType(0), RealType(1), RealType(1), RealType(1));
		lib_xr_bridge_set_matrix(gm.Real(IntType(0)), gm.Real(IntType(1)), gm.Real(IntType(2)), gm.Real(IntType(3)), gm.Real(IntType(4)), gm.Real(IntType(5)), gm.Real(IntType(6)), gm.Real(IntType(7)), gm.Real(IntType(8)), gm.Real(IntType(9)), gm.Real(IntType(10)), gm.Real(IntType(11)), gm.Real(IntType(12)), gm.Real(IntType(13)), gm.Real(IntType(14)), gm.Real(IntType(15)));
		lib_xr_bridge_set_tex_for(groundKey);
		lib_xr_bridge_draw_vbuffer(gvbuf, blend, IntType(0));
	}

	RealType xr_bridge_frame(ScopeAny self)
	{
		if (!is_cpp())
		{
			global::_app->xr_bridge_did_render = false;
			return IntType(0);
		}
		StringType prefix = environment_get_variable("XR_BRIDGE");
		if (prefix == "" || string(prefix) == "-1")
		{
			global::_app->xr_bridge_did_render = false;
			return IntType(0);
		}
		// S83: the new per-draw color-transform + camera-overlay exports
		// (defined in XrBridgeLoader.cpp; optional in older dlls).
		extern RealType lib_xr_bridge_set_draw_colors_ext(RealType rgbAdd, RealType rgbSub, RealType hsbAdd, RealType hsbSub, RealType hsbMul);
		extern RealType lib_xr_bridge_set_overlay(RealType color, RealType percent);
		extern RealType lib_xr_bridge_set_bloom(RealType enabled, RealType threshold, RealType intensity, RealType radius, RealType ratio, RealType blendColor, RealType bladeAmount, RealType bladeAngle);
		extern RealType lib_xr_bridge_set_ca(RealType enabled, RealType blurAmount, RealType distortChannels, RealType redOffset, RealType greenOffset, RealType blueOffset);
		extern RealType lib_xr_bridge_set_lens_dirt(RealType enabled, RealType radius,
			RealType intensity, RealType power, RealType texSprite);
		extern RealType lib_xr_bridge_set_dof(RealType enabled, RealType depth, RealType range,
			RealType fadeSize, RealType blurSize, RealType blurRatio, RealType bias,
			RealType threshold, RealType gain, RealType fringe, RealType angleRed,
			RealType angleGreen, RealType angleBlue, RealType strengthRed,
			RealType strengthGreen, RealType strengthBlue, RealType bladeAmount,
			RealType bladeAngle, RealType nearPlane, RealType farPlane);
		extern RealType lib_xr_bridge_set_distort(RealType enabled, RealType amount, RealType repeatImage, RealType zoomAmount);
		extern RealType lib_xr_bridge_set_cc(RealType enabled, RealType contrast, RealType brightness, RealType saturation, RealType vibrance, RealType colorBurn);
		extern RealType lib_xr_bridge_set_grain_vignette(RealType grainEnabled, RealType grainStrength, RealType grainSaturation, RealType grainSize, RealType grainTime, RealType vignetteEnabled, RealType vignetteRadius, RealType vignetteSoftness, RealType vignetteStrength, RealType vignetteColor);
		extern RealType lib_xr_bridge_set_draw_cull(RealType cull);
		s_gmlFrame += IntType(1);
		// S179: THE PACING AUTHORITY. The draw event fires ~24x per
		// rendered frame (the dll's encoder throttles), so MI's
		// exportmovie_frame counter runs ~24x ahead of the actual renders
		// and timeline_marker leaps ~24 sub-steps per rendered frame: the
		// dance teleported between poses (the "joint crack"), the values
		// skipped their keyframes, the textures strobed. The bridge is the
		// render owner - the marker = start + rendered/fps, EXACTLY.
		{
			RealType fps = 30.0;
			RealType pf = (RealType)ObjType(obj_popup, sInt(popup_exportmovie))->framespersecond;
			if (pf > RealType(0)) fps = pf;
			global::_app->timeline_marker = global::_app->exportmovie_marker_start
				+ (RealType)(s_gmlFrame - IntType(1)) / fps;
		}
		// S169 FIX: advance the realtime animation clock. Native does it in
		// the export encode block (Gml_Scripts_30 L916) AFTER the frame; the
		// bridge's xr_bridge_finish(true) returns before that line, so
		// current_step froze at the start marker => every current_step-driven
		// procedural animation (the figure's dance pose at scene 3) froze =>
		// the pose diverged from native (the figure 1.38x taller on screen =
		// the "joint crack" the user reported at the waist/chest).
		global::current_step += round(60.0 / ObjType(obj_popup, sInt(popup_exportmovie))->framespersecond);
		// S169c: the animation-clock dump - the FULL-precision marker, both
		// clocks, and the fps the S169 advance reads. One line per frame.
		log({ "ANIM f=" + string(s_gmlFrame)
			+ " mk=" + string(global::_app->timeline_marker)
			+ " cstep=" + string(global::current_step)
			+ " bgt=" + string(global::_app->background_time)
			+ " emf=" + string(global::_app->exportmovie_frame)
			+ " fps=" + string(ObjType(obj_popup, sInt(popup_exportmovie))->framespersecond) });
		if (!s_bridgeReady)
		{
			VarType r = lib_xr_bridge_init(global::_app->project_video_width, global::_app->project_video_height, prefix);
			if (r <= IntType(0))
			{
				log({ "XR bridge init failed" });
				s_bridgeReady = false;
				global::_app->xr_bridge_did_render = false;
				return IntType(0);
			}
			s_bridgeReady = true;
			log({ "XR bridge init ok", string(global::_app->project_video_width) + "x" + string(global::_app->project_video_height) });
			lib_xr_bridge_auto_tex();
		}
		BoolType profOn = (environment_get_variable("XR_FRAME_PROF") == "1");
		// S116: leave finalization to xr_bridge_finish(), called by
		// export_update before it can encode another frame. Finalizing here
		// freed videoCodecContext while export_update still called movie_frame.
		if (s_xrCloseFinalize)
		{
			global::_app->xr_bridge_did_render = false;
			return IntType(0);
		}
		IntType pt = IntType(0);
		if (profOn)
			pt = current_time();
		// S33: render_start runs render_update_text()/render_update_item()
		// BEFORE the world pass - the bridge bypasses render_start, so
		// without these the text sprites (and item textures) were generated
		// once in the editor and never updated during the export.
		render_update_text();
		render_update_item();
		if (profOn) { s_profText += current_time() - pt; pt = current_time(); }
		// S36: scene lights + camera post (the native
		// shader_color_fog_lights_set inputs, read engine-side by the loader).
		lib_xr_bridge_set_lights_app();
		// S4b: per-frame per-type texture registration (native-equivalent).
		xr_bridge_register_textures(self);
		// S138d: re-push ALL texture pages AFTER the lazy paints. auto_tex
		// runs ONCE at init (before any paint landed) and the registration
		// loop only covers BODYPART/BLOCK/SCENERY/ITEM - a PICTURE tl's page
		// stayed frozen at the init-time snapshot: its texels were still
		// alpha=0, the quad discarded, and the background showed through
		// (issue #1). The dll's content-hash dedupe makes unchanged pages
		// nearly free; changed pages get a fresh GL name with the CURRENT
		// D3D content (S138b pushes the live GPU readback, not the mirror).
		lib_xr_bridge_auto_tex();
		if (profOn) { s_profReg += current_time() - pt; pt = current_time(); }

		// Camera (GML L73-80 + render_update_camera's Camera Shake).
		if (global::_app->timeline_camera != null_)
		{
			VarType cam = global::_app->timeline_camera;
			VarType camv = idVar(cam, value);
			// tl.matrix is a VARIANT member (holding the 16-array) - idMat
			// (GetMatRef) would FATAL "expected Matrix, actual: Variant".
			// Pattern from the generated tl_update_matrix (Scripts68 L66).
			MatrixType cm = array_copy_1d(idVar(cam, matrix));
			if (camv.Value(e_value_CAM_SHAKE) > 0)
			{
				// Keep native's Simplex inputs and shakemat * camera-matrix order.
				// Mode 0 is rotational; mode 1 (this project's default) is positional.
				const RealType shakeTime = (RealType)global::_app->timeline_marker / global::_app->project_tempo;
				VecType shake = vec3(
					simplex_lib({ shakeTime * camv.Value(e_value_CAM_SHAKE_SPEED_X) }) * camv.Value(e_value_CAM_SHAKE_STRENGTH_X),
					simplex_lib({ shakeTime * camv.Value(e_value_CAM_SHAKE_SPEED_Y), IntType(1000) }) * camv.Value(e_value_CAM_SHAKE_STRENGTH_Y),
					simplex_lib({ shakeTime * camv.Value(e_value_CAM_SHAKE_SPEED_Z), IntType(2000) }) * camv.Value(e_value_CAM_SHAKE_STRENGTH_Z));
				MatrixType shakemat = camv.Value(e_value_CAM_SHAKE_MODE) > 0 ?
					matrix_create(shake, vec3(IntType(0)), vec3(IntType(1))) :
					matrix_create(vec3(IntType(0)), shake, vec3(IntType(1)));
				cm = matrix_multiply(shakemat, cm);
			}
			VecType pos = point3D(cm.Value(MAT_X), cm.Value(MAT_Y), cm.Value(MAT_Z));
			VecType to = point3D_mul_matrix(point3D(IntType(0), IntType(1), IntType(0)), cm);
			lib_xr_bridge_begin_frame(max({ IntType(1), camv.Value(e_value_CAM_FOV) }),
				pos.Real(X_), pos.Real(Y_), pos.Real(Z_), to.Real(X_), to.Real(Y_), to.Real(Z_),
				cm.Value(IntType(8)), cm.Value(IntType(9)), cm.Value(IntType(10)));
		}
		// S4t: native background (sky color + optional full-screen image).
		lib_xr_bridge_set_bg(global::_app->background_sky_color);
		if (global::_app->background_image_show > 0 && global::_app->background_image != null_ && global::_app->background_image_type == "image")
			lib_xr_bridge_set_bg_image(idVar(global::_app->background_image, texture));
		// S83: native camera color overlay (render_high_overlay + shader_color_camera_set):
		// the whole frame mixes toward the camera's MIX_COLOR by MIX_PERCENT
		// when the camera's colors flag is on. The bridge has no overlay pass -
		// the dll applies it on the CPU at readback.
		// S83b FIX: render_camera_colors is COMPUTED in render_start (GML L68-75)
		// and the bridge bypasses render_start - compute it here from the
		// camera's own values (the regenerated CI globals lack the symbol).
		{
			VarType cam = global::_app->timeline_camera;
			VarType camv = idVar(cam, value);
			const bool camColors = (RealType(camv.Value(e_value_ALPHA)) < 1.0 ||
				RealType(camv.Value(e_value_EMISSIVE)) > 0.0 ||
				RealType(camv.Value(e_value_MIX_COLOR)) != 0.0 ||
				RealType(camv.Value(e_value_RGB_ADD)) != 0.0 ||
				RealType(camv.Value(e_value_RGB_SUB)) != 0.0 ||
				RealType(camv.Value(e_value_RGB_MUL)) != 16777215.0 ||
				RealType(camv.Value(e_value_HSB_ADD)) != 0.0 ||
				RealType(camv.Value(e_value_HSB_SUB)) != 0.0 ||
				RealType(camv.Value(e_value_HSB_MUL)) != 16711680.0);
			RealType ovPct = camColors ? RealType(camv.Value(e_value_MIX_PERCENT)) : RealType(0);
			RealType ovCol = camColors ? RealType(camv.Value(e_value_MIX_COLOR)) : RealType(0);
			lib_xr_bridge_set_overlay(ovCol, ovPct);
			// Native render_start's render_camera_bloom condition. Bloom itself
			// runs in the DLL after object glow, before the frame is encoded.
			const RealType bloomEnabled = (global::render_effects > 0 &&
				RealType(camv.Value(e_value_CAM_BLOOM)) > 0 && !(global::render_pass > 0));
			lib_xr_bridge_set_bloom(bloomEnabled,
				camv.Value(e_value_CAM_BLOOM_THRESHOLD),
				camv.Value(e_value_CAM_BLOOM_INTENSITY),
				camv.Value(e_value_CAM_BLOOM_RADIUS),
				camv.Value(e_value_CAM_BLOOM_RATIO),
				camv.Value(e_value_CAM_BLOOM_BLEND),
				camv.Value(e_value_CAM_BLADE_AMOUNT),
				camv.Value(e_value_CAM_BLADE_ANGLE));
			// Native post order: DOF -> Bloom -> lens dirt -> CA -> Distort -> CC -> Grain -> Vignette.
			const RealType dofEnabled = (global::render_effects > 0 &&
				RealType(camv.Value(e_value_CAM_DOF)) > 0 && !(global::render_pass > 0));
			lib_xr_bridge_set_dof(dofEnabled,
				camv.Value(e_value_CAM_DOF_DEPTH),
				camv.Value(e_value_CAM_DOF_RANGE),
				camv.Value(e_value_CAM_DOF_FADE_SIZE),
				camv.Value(e_value_CAM_DOF_BLUR_SIZE),
				camv.Value(e_value_CAM_DOF_BLUR_RATIO),
				camv.Value(e_value_CAM_DOF_BIAS),
				camv.Value(e_value_CAM_DOF_THRESHOLD),
				camv.Value(e_value_CAM_DOF_GAIN),
				camv.Value(e_value_CAM_DOF_FRINGE),
				camv.Value(e_value_CAM_DOF_FRINGE_ANGLE_RED),
				camv.Value(e_value_CAM_DOF_FRINGE_ANGLE_GREEN),
				camv.Value(e_value_CAM_DOF_FRINGE_ANGLE_BLUE),
				camv.Value(e_value_CAM_DOF_FRINGE_RED),
				camv.Value(e_value_CAM_DOF_FRINGE_GREEN),
				camv.Value(e_value_CAM_DOF_FRINGE_BLUE),
				camv.Value(e_value_CAM_BLADE_AMOUNT),
				camv.Value(e_value_CAM_BLADE_ANGLE),
				1.0,
				global::_app->project_render_distance);
			{
				const VarType lensTexObj = camv.Value(e_value_TEXTURE_OBJ);
				const RealType lensEnabled = (global::render_effects > 0 &&
					RealType(camv.Value(e_value_CAM_LENS_DIRT)) > 0 &&
					lensTexObj != null_ && !(global::render_pass > 0));
				const RealType texSprite = lensEnabled > 0 ? idVar(lensTexObj, texture) : RealType(0);
				lib_xr_bridge_set_lens_dirt(lensEnabled,
					camv.Value(e_value_CAM_LENS_DIRT_RADIUS),
					camv.Value(e_value_CAM_LENS_DIRT_INTENSITY),
					camv.Value(e_value_CAM_LENS_DIRT_POWER),
					texSprite);
			}
			const RealType caEnabled = (global::render_effects > 0 &&
				RealType(camv.Value(e_value_CAM_CA)) > 0 && !(global::render_pass > 0));
			lib_xr_bridge_set_ca(caEnabled,
				camv.Value(e_value_CAM_CA_BLUR_AMOUNT),
				camv.Value(e_value_CAM_CA_DISTORT_CHANNELS),
				camv.Value(e_value_CAM_CA_RED_OFFSET),
				camv.Value(e_value_CAM_CA_GREEN_OFFSET),
				camv.Value(e_value_CAM_CA_BLUE_OFFSET));
			const RealType distortEnabled = (global::render_effects > 0 &&
				RealType(camv.Value(e_value_CAM_DISTORT)) > 0 && !(global::render_pass > 0));
			lib_xr_bridge_set_distort(distortEnabled,
				camv.Value(e_value_CAM_DISTORT_AMOUNT),
				camv.Value(e_value_CAM_DISTORT_REPEAT),
				camv.Value(e_value_CAM_DISTORT_ZOOM_AMOUNT));
			const RealType ccEnabled = (global::render_effects > 0 &&
				RealType(camv.Value(e_value_CAM_COLOR_CORRECTION)) > 0 && !(global::render_pass > 0));
			lib_xr_bridge_set_cc(ccEnabled,
				camv.Value(e_value_CAM_CONTRAST),
				camv.Value(e_value_CAM_BRIGHTNESS),
				camv.Value(e_value_CAM_SATURATION),
				camv.Value(e_value_CAM_VIBRANCE),
				camv.Value(e_value_CAM_COLOR_BURN));
			// The Grain seed is background_time exactly as in render_high_grain.
			const RealType grainEnabled = (global::render_effects > 0 &&
				RealType(camv.Value(e_value_CAM_GRAIN)) > 0 && !(global::render_pass > 0));
			const RealType vignetteEnabled = (global::render_effects > 0 &&
				RealType(camv.Value(e_value_CAM_VIGNETTE)) > 0 && !(global::render_pass > 0));
			lib_xr_bridge_set_grain_vignette(grainEnabled,
				camv.Value(e_value_CAM_GRAIN_STRENGTH),
				camv.Value(e_value_CAM_GRAIN_SATURATION),
				camv.Value(e_value_CAM_GRAIN_SIZE),
				global::_app->background_time,
				vignetteEnabled,
				camv.Value(e_value_CAM_VIGNETTE_RADIUS),
				camv.Value(e_value_CAM_VIGNETTE_SOFTNESS),
				camv.Value(e_value_CAM_VIGNETTE_STRENGTH),
				camv.Value(e_value_CAM_VIGNETTE_COLOR));
		}
		// XR1FIX: native render_start refreshes render_visible for EVERY
		// timeline right before render_world (render_start.gml L46-48:
		// "with (obj_timeline) render_visible = tl_get_visible()"). The
		// bridge replaced the pipeline entry, so render_visible stayed at
		// the LAST native render's value (the editor preview). Two
		// consumers break on the stale value:
		// 1. app_update_animate's texture invalidation gates
		//    render_update_tl_resource() on render_visible - with it
		//    stale-false, model_part_shape_tex[] never rebuilds when the
		//    timeline animates a bodypart's TEXTURE_OBJ, and the draw
		//    path keeps registering the PREVIOUS timeline state's
		//    texture (the giant character's limbs sampled a black page
		//    region = issue #1's black spot at m1464).
		// 2. the S138c2 visibility gate already reads it fresh - this
		//    refresh also makes that gate truly per-frame.
		withAll (obj_timeline, global::_app->id)
			self->render_visible = tl_get_visible(ScopeAny(self));
		bool sGroundDrawn = false;
		for (IntType i = IntType(0); i < ds_list_size(global::render_list); i++)
		{
			VarType tl = DsList(global::render_list).Value(i);
			if (tl == global::_app->timeline_camera)
				continue;
			// S156: the per-tl visibility-state dump (direct C++ IO - the GML
			// file layer is dead in the C++ build). Env XR_TLDUMP_ALL=1: one
			// line per tl per frame with every gate native's render_world_tl
			// evaluates, so a "why does the bridge render X but native does
			// not" question (the giant tl 141853 rendered in the bridge,
			// absent in native's frame) is answered by data instead of theory.
			{
				static IntType sTlDumpOn = -1;
				if (sTlDumpOn == -1)
					sTlDumpOn = (environment_get_variable("XR_TLDUMP_ALL") == "1") ? IntType(1) : IntType(0);
				if (sTlDumpOn == 1)
				{
					static std::ofstream sTlDump;
					if (!sTlDump.is_open())
					{
						StringType dp = prefix + "_tldump.txt";
						sTlDump.open(string(dp).ToStdString(), std::ios::app);
					}
					if (sTlDump.is_open())
					{
						// S156b: render_visible/placed are BOOLEAN_t members -
						// GetVarRef FATALs ("expected Variant, actual: Boolean",
						// the first S156 run died on the first tl). The typed
						// accessor idBool(id, member) is the correct read.
						sTlDump << "TL f=" << (long long)s_gmlFrame
							<< " id=" << string(tl).ToStdString()
							<< " type=" << string(idVar(tl, type)).ToStdString()
							<< " vis=" << string(idArr(tl, value_inherit).Value(e_value_VISIBLE)).ToStdString()
							<< " rendvis=" << (idBool(tl, render_visible) ? 1 : 0)
							<< " alpha=" << string(idArr(tl, value_inherit).Value(e_value_ALPHA)).ToStdString()
							<< " lq=" << string(idVar(tl, lq_hiding)).ToStdString()
							<< " hq=" << string(idVar(tl, hq_hiding)).ToStdString()
							<< " placed=" << (idBool(tl, placed) ? 1 : 0)
							<< " glow=" << string(idVar(tl, glow)).ToStdString()
							<< " onlyglow=" << string(idVar(tl, only_render_glow)).ToStdString()
							<< " hide=" << string(idVar(tl, hide)).ToStdString()
							<< " depth=" << string(idVar(tl, depth)).ToStdString()
							<< "\n";
					}
				}
			}
			// S159: the matrix-chain dump for ONE tl (env XR_MATRIXDUMP_TL=<id>).
			// The giant tl 141853 renders displaced (bridge: wood spans the
			// left edge x[0,400]; native: wood at x[1000,1600], and native's
			// pixel at the bridge's wood is the FLOOR + red light, not wood -
			// a real geometric displacement). This dump answers "matrix wrong
			// vs matrix applied wrong vs stale vertex buffer": matrix_render
			// is the composed world matrix the draw consumes; the dll-side
			// XR_BBOXDUMP_TL (xr_bridge.cpp) dumps the BAKED vertex bbox of
			// the same draw - if they disagree, the buffer is stale (XR1VB2
			// rebuild timing), not the matrix.
			{
				static StringType sMtxDumpTl;
				static bool sMtxDumpInit = false;
				if (!sMtxDumpInit)
				{
					sMtxDumpInit = true;
					StringType ev = environment_get_variable("XR_MATRIXDUMP_TL");
					if (ev != "")
						sMtxDumpTl = ev;
				}
				if (sMtxDumpTl != "" && string(tl).ToStdString() == sMtxDumpTl.ToStdString())
				{
					static std::ofstream sMtxDump;
					if (!sMtxDump.is_open())
					{
						StringType dp = prefix + "_mtx.txt";
						sMtxDump.open(string(dp).ToStdString(), std::ios::app);
					}
					if (sMtxDump.is_open())
					{
						// S159c: the tl-level gates the S156 dump missed. Native
						// render_world_tl L1067: !place_tl_render && (placed ||
						// parent_is_placed) -> SKIP. The bridge walk has NO such
						// gate - if the giant carries placed/parent_is_placed=1
						// (a saved mid-placement state), native skips the draw
						// while the bridge renders it: the displaced slab.
						// Plus the block_vbuffer emptiness table (native skips
						// empty [d][c] buffers; a walk-time/native-time content
						// difference would show here).
						sMtxDump << "MTX f=" << (long long)s_gmlFrame
							<< " id=" << string(tl).ToStdString()
							<< " placed=" << (idBool(tl, placed) ? 1 : 0)
							<< " parentIsPlaced=" << (idBool(tl, parent_is_placed) ? 1 : 0)
							<< " placeTlRender=" << ((global::_app->place_tl_render) ? 1 : 0)
							<< " rendvis=" << (idBool(tl, render_visible) ? 1 : 0)
							<< " vbEmpty=";
						for (IntType d = IntType(0); d < IntType(3); d++)
							for (IntType c = IntType(0); c < IntType(12); c++)
							{
								VarType vb = idVar(idVar(tl, temp), block_vbuffer)[d][c];
								sMtxDump << ((vb == null_ || vbuffer_is_empty(vb)) ? 1 : 0);
							}
						sMtxDump << std::setprecision(6);
						// matrix is a VARIANT member (the 16-array) - the
						// idMat/GetMatRef read FATALs on it (see the camera
						// block note); array_copy_1d is the correct read.
						MatrixType bm = array_copy_1d(idVar(tl, matrix));
						MatrixType lm = idMat(tl, matrix_local);
						MatrixType pm = idMat(tl, matrix_parent);
						MatrixType rm = idMat(tl, matrix_render);
						sMtxDump << "\n  matrix       =";
						for (IntType mi = IntType(0); mi < IntType(16); mi++) sMtxDump << " " << (double)bm.Real(mi);
						sMtxDump << "\n  matrix_local =";
						for (IntType mi = IntType(0); mi < IntType(16); mi++) sMtxDump << " " << (double)lm.Real(mi);
						sMtxDump << "\n  matrix_parent=";
						for (IntType mi = IntType(0); mi < IntType(16); mi++) sMtxDump << " " << (double)pm.Real(mi);
						sMtxDump << "\n  matrix_render=";
						for (IntType mi = IntType(0); mi < IntType(16); mi++) sMtxDump << " " << (double)rm.Real(mi);
						sMtxDump << "\n";
					}
				}
			}
			// S163b: the per-tl WALK log (XFAWA_WALKLOG=1) - the name, the type
			// and matrix_render per tl per frame, via direct C++ IO (the GML
			// file layer is dead). matrix_render = what native's
			// render_world_tl passes to matrix_set - by definition THE
			// native-consumed data. The comparison with the dll's
			// xr_drawlog.txt (the consumed bbox/matrix) = the delivery
			// fidelity per OBJECT NAME (the surface elevation, the joint
			// cracks, the untextured models - all by name).
			{
				static int sWalkLogOn = -1;
				if (sWalkLogOn < 0)
					sWalkLogOn = (environment_get_variable("XFAWA_WALKLOG") == "1") ? IntType(1) : IntType(0);
				if (sWalkLogOn == 1)
				{
					static std::ofstream sWalkLog;
					if (!sWalkLog.is_open())
					{
						StringType dp = prefix + "_walklog.txt";
						sWalkLog.open(string(dp).ToStdString(), std::ios::app);
					}
					if (sWalkLog.is_open())
					{
						MatrixType rm = idMat(tl, matrix_render);
						sWalkLog << "WLOG f=" << (long long)s_gmlFrame
							<< " id=" << string(tl).ToStdString()
							<< " type=" << string(idVar(tl, type)).ToStdString()
							<< " name=" << string(idVar(tl, name)).ToStdString() << " rm=[";
						for (IntType wi = IntType(0); wi < IntType(16); wi++) {
							sWalkLog << string(rm.Real(wi)).ToStdString();
							if (wi < IntType(15)) sWalkLog << ",";
						}
						sWalkLog << "]\n";
					}
				}
			}
			// S169b: the pose-value dump (XFAWA_POSELOG=1) - the interpolated
	// value_inherit POS/ROT per tl per frame. Decides offline whether the
	// figure's tl VALUES update across markers (then the frozen pose = the
	// stale model vbuffer rebuild) or freeze (then tl_update_values is
	// broken) - the last unverified link in the pose-freeze chain.
	{
		static IntType sPoseLogOn = -1;
		if (sPoseLogOn < 0)
			sPoseLogOn = (environment_get_variable("XFAWA_POSELOG") == "1") ? IntType(1) : IntType(0);
		if (sPoseLogOn == 1)
		{
			static std::ofstream sPoseLog;
			if (!sPoseLog.is_open())
			{
				StringType pp = prefix + "_poselog.txt";
				sPoseLog.open(string(pp).ToStdString(), std::ios::app);
			}
			if (sPoseLog.is_open())
			{
				sPoseLog << "POSE f=" << (long long)s_gmlFrame
					<< " id=" << string(tl).ToStdString()
					<< " type=" << string(idVar(tl, type)).ToStdString()
					<< " pos=(" << string(idArr(tl, value_inherit).Value(e_value_POS_X)).ToStdString()
					<< "," << string(idArr(tl, value_inherit).Value(e_value_POS_Y)).ToStdString()
					<< "," << string(idArr(tl, value_inherit).Value(e_value_POS_Z)).ToStdString()
					<< ") rot=(" << string(idArr(tl, value_inherit).Value(e_value_ROT_X)).ToStdString()
					<< "," << string(idArr(tl, value_inherit).Value(e_value_ROT_Y)).ToStdString()
					<< "," << string(idArr(tl, value_inherit).Value(e_value_ROT_Z)).ToStdString()
					<< ")\n";
			}
		}
	}
	// S133: native render_world splits the render_list at depth 0 and
			// draws the GROUND pass in between (Gml_Scripts_50 render_world
			// L847-853). The bridge skipped it entirely, so the floor
			// rendered as the black clear color wherever no mesh covered it
			// (issue #1 "unlit areas all black" floor hotspots at f1464).
			if (!sGroundDrawn && idVar(tl, depth) >= IntType(0))
			{
				sGroundDrawn = true;
				XrBridgeDrawGround();
			}
			// S56n DIAG: the FULL tl census - frame 600 originally; moved to a
			// window around the frame-173 crash (the tl that enters
			// render_list there is the crash suspect). 0-indexed enum:
			// 0=CHARACTER 1=SPECIAL_BLOCK 2=SCENERY 3=ITEM 4=BLOCK 5=BODYPART
			// 6=PARTICLE_SPAWNER 7=TEXT 8=CUBE 9=CONE 10=CYLINDER 11=SPHERE
			// 12=SURFACE 13=MODEL 14=CAMERA 15=SPOT_LIGHT 16=POINT_LIGHT
			// 17=FOLDER 18=BACKGROUND 19=AUDIO 20=PATH 21=PATH_POINT
			// 22=LIGHT_SOURCE 23=SHAPE
			if ((s_gmlFrame >= IntType(170) && s_gmlFrame <= IntType(210)) || (s_gmlFrame >= IntType(590) && s_gmlFrame <= IntType(610)))
			{
				IntType censusFile = file_text_open_append(prefix + "_tlcensus.txt");
				if (censusFile > IntType(0))
				{
					file_text_write_string(censusFile, "i=" + string(i) + " id=" + string(tl) + " name=" + string(idVar(tl, name)) + " type=" + string(idVar(tl, type)) + " depth=" + string(idVar(tl, depth)) + " vis=" + string(idArr(tl, value_inherit).Value(e_value_VISIBLE)) + " alpha=" + string(idArr(tl, value_inherit).Value(e_value_ALPHA)) + " mat=(" + string(idMat(tl, matrix_render).Real(IntType(12))) + "," + string(idMat(tl, matrix_render).Real(IntType(13))) + "," + string(idMat(tl, matrix_render).Real(IntType(14))) + ")");
					StringType lowerName = string_lower(idVar(tl, name));
					if (string_pos("eyelid", lowerName) > IntType(0) || string_pos("pupil", lowerName) > IntType(0) || string_pos("left", lowerName) > IntType(0) || string_pos("right", lowerName) > IntType(0))
					{
						file_text_write_string(censusFile, " SCA=(" + string(sqrt(idMat(tl, matrix_render).Real(IntType(0)) * idMat(tl, matrix_render).Real(IntType(0)) + idMat(tl, matrix_render).Real(IntType(1)) * idMat(tl, matrix_render).Real(IntType(1)) + idMat(tl, matrix_render).Real(IntType(2)) * idMat(tl, matrix_render).Real(IntType(2)))) + "," + string(sqrt(idMat(tl, matrix_render).Real(IntType(4)) * idMat(tl, matrix_render).Real(IntType(4)) + idMat(tl, matrix_render).Real(IntType(5)) * idMat(tl, matrix_render).Real(IntType(5)) + idMat(tl, matrix_render).Real(IntType(6)) * idMat(tl, matrix_render).Real(IntType(6)))) + "," + string(sqrt(idMat(tl, matrix_render).Real(IntType(8)) * idMat(tl, matrix_render).Real(IntType(8)) + idMat(tl, matrix_render).Real(IntType(9)) * idMat(tl, matrix_render).Real(IntType(9)) + idMat(tl, matrix_render).Real(IntType(10)) * idMat(tl, matrix_render).Real(IntType(10)))) + ")" + " localSCA=(" + string(idVar(tl, value).Value(e_value_SCA_X)) + "," + string(idVar(tl, value).Value(e_value_SCA_Y)) + "," + string(idVar(tl, value).Value(e_value_SCA_Z)) + ")");
					}
					// S78h: full 16-value matrix dump for the eye-region tls
					// (ITEM/CUBE/FOLDER) - the pupil's composition is visible
					// per frame; horizontal-vs-vertical becomes arithmetic.
					if (idVar(tl, type) == e_tl_type_ITEM || idVar(tl, type) == e_tl_type_CUBE || idVar(tl, type) == e_tl_type_FOLDER)
					{
						StringType m16 = " MAT16=[";
						for (IntType mi = IntType(0); mi < IntType(16); mi++)
						{
							m16 += string(idMat(tl, matrix_render).Real(mi));
							if (mi < IntType(15))
								m16 += ",";
						}
						m16 += "]";
						file_text_write_string(censusFile, m16);
					}
					file_text_writeln(censusFile);
					file_text_close(censusFile);
				}
			}
			// S71 DIAG: pupil/eye/ITEM visibility trace over the eye segment.
			// S83b: also the surface segment (the missing same-named surfaces).
			if ((s_gmlFrame >= IntType(575) && s_gmlFrame <= IntType(595)) ||
				(s_gmlFrame >= IntType(174) && s_gmlFrame <= IntType(175)))
			{
				StringType nl71 = string_lower(idVar(tl, name));
				if (string_pos("pupil", nl71) > IntType(0) || string_pos("eye", nl71) > IntType(0) || idVar(tl, type) == e_tl_type_ITEM || idVar(tl, type) == e_tl_type_SURFACE)
				{
					RealType culled = IntType(0);
					StringType cullReason = "-";
					if (!idArr(tl, value_inherit).Value(e_value_VISIBLE))
					{
						culled = IntType(1);
						cullReason = "vis";
					}
					else
						if ((idArr(tl, value_inherit).Value(e_value_ALPHA) * IntType(1000)) == IntType(0))
						{
							culled = IntType(1);
							cullReason = "alpha";
						}
						else
							if ((global::_app->exportmovie_high_quality > 0 && idVar(tl, hq_hiding) > 0) || (!(global::_app->exportmovie_high_quality > 0) && idVar(tl, lq_hiding) > 0))
							{
								culled = IntType(1);
								cullReason = "hqlq";
							}
							else
								if (idVar(tl, hide) > 0 && !global::render_hidden)
								{
									culled = IntType(1);
									cullReason = "hide";
								}
								else
									if (idVar(tl, glow) > 0 && idVar(tl, only_render_glow) > 0)
									{
										culled = IntType(1);
										cullReason = "glow";
									}
					IntType diagFile = file_text_open_append(prefix + "_pupilvis.txt");
					if (diagFile > IntType(0))
					{
						file_text_write_string(diagFile, "f" + string(s_gmlFrame) + " id=" + string(tl) + " name=" + string(idVar(tl, name)) + " type=" + string(idVar(tl, type)) + " hide=" + string(idVar(tl, hide)) + " rh=" + string(global::render_hidden) + " hq=" + string(idVar(tl, hq_hiding)) + " lq=" + string(idVar(tl, lq_hiding)) + " vis=" + string(idArr(tl, value_inherit).Value(e_value_VISIBLE)) + " alpha=" + string(idArr(tl, value_inherit).Value(e_value_ALPHA)) + " culled=" + string(culled) + " why=" + cullReason + " pos=(" + string(idMat(tl, matrix_render).Real(IntType(12))) + "," + string(idMat(tl, matrix_render).Real(IntType(13))) + "," + string(idMat(tl, matrix_render).Real(IntType(14))) + ")");
						file_text_writeln(diagFile);
						file_text_close(diagFile);
					}
				}
			}
			// S138i: the type gate - native render_world_tl's switch has NO
			// SURFACE case, BUT its DEFAULT case (Gml_Scripts_51 L1276-1294)
			// renders unlisted types via render_world_shape (the temp's
			// shape_vbuffer + shape texture + SURFACE face_camera). So
			// SURFACE tls DO render - through the SHAPE path below (the
			// default case here routes there). Do NOT skip them: the meme's
			// overlay layers (the red/black flashes) live on SURFACE tls;
			// skipping them removed legitimate scene content (the S138i
			// over-correction - "误伤平民").
			// S4k: native visibility culling (render_world_tl L22 + L71).
			if (!idArr(tl, value_inherit).Value(e_value_VISIBLE))
				continue;
			if ((idArr(tl, value_inherit).Value(e_value_ALPHA) * IntType(1000)) == IntType(0))
				continue;
			// S4q: HQ/LQ hide flags (the export-only hiding layer).
			if ((global::_app->exportmovie_high_quality > 0 && idVar(tl, hq_hiding) > 0) || (!(global::_app->exportmovie_high_quality > 0) && idVar(tl, lq_hiding) > 0))
				continue;
			// S4u: the timeline eye toggle (hide=true tls never render).
			if (idVar(tl, hide) > 0 && !global::render_hidden)
				continue;
			// S138c: the render_world_tl visibility gate (native Gml_Scripts_51
			// L1002 + L1034) - without it, tls the native renderer SKIPS
			// (render_visible=false) get drawn here as their raw state: the
			// picture quad (mixPct=1 -> mixCol black) painted a solid black
			// rectangle over the lit wall (issue #1's black band).
			// S138c2: computed FRESH per tl_get_visible() (Gml_Scripts_66
			// L922) - render_start does NOT run in the XR flow (the bridge
			// replaced the pipeline entry; S33 calls render_update_text/item
			// manually), so the render_visible member holds the LAST native
			// render's value and must not be trusted.
			{
				bool visOk = true;
				if (global::render_view_current != null_)
				{
					if (!idArr(tl, value_inherit).Value(e_value_VISIBLE))
						visOk = false;
					else if (idVar(tl, hide) > 0 && !global::render_hidden)
						visOk = false;
					else if (global::_app->exportmovie_high_quality > 0)
					{
						if (idVar(tl, hq_hiding) > 0)
							visOk = false;
					}
					else if (idVar(tl, lq_hiding) > 0)
						visOk = false;
				}
				if (!visOk)
					continue;
				if ((idArr(tl, value_inherit).Value(e_value_ALPHA) * IntType(1000)) == IntType(0))
					continue;
			}
			// S56: glow objects with only_render_glow render ONLY in the
			// COLOR_GLOW pass, never in the main color pass.
			if (idVar(tl, glow) > 0 && idVar(tl, only_render_glow) > 0)
				continue;
			// S83b: per-object culling. The mesh windings differ per builder
			// (empirical): the eyelid CUBES need cull FRONT (the blocking
			// wall is CCW - culling it reveals the pupil); the SURFACE/shape
			// quads AND the SCENERY/BLOCK vbuffers are CCW-front and need
			// cull BACK (cull FRONT deleted them = the black frames).
			// 0=off 1=front 2=back.
			// S83c: the tl's own backfaces flag OVERRIDES the type default -
			// double-sided objects (backfaces=true, e.g. the "tim" text
			// surface) render with NO culling (native render_set_culling(!backfaces)
			// disables it for them too).
			// S161: the type-based cullMode=2 overrides REMOVED - native has
			// ONE rule for all tls: render_set_culling(!(backfaces > 0)).
			// The old type table was the S83-era compensation for other bugs,
			// and its cull-BACK mapping for BLOCK/SCENERY/SURFACE is the
			// INVERSE of native's D3D cull (GL and D3D winding conventions
			// are opposite) - it rendered the giant tl 141853's BACK face
			// (inside-out structure) where native culls it, and culled its
			// camera-facing faces (the user's spin experiment: the interior
			// visible at rotation angles where a face points at the camera).
			IntType cullMode = IntType(1);
			if (idVar(tl, backfaces) > IntType(0))
				cullMode = IntType(0);
			lib_xr_bridge_set_draw_cull(cullMode);
			// S131diag: env-gated per-tl trace (XR_TLTRACE=1) for the marker
			// 1365 FATAL "Value() const on invalid type Undefined" - the
			// last TLTRACE line before death names the stale/undefined tl
			// and whether idVar(tl, type) still resolves.
			{
				static IntType sTraceOn = -1;
				if (sTraceOn == -1)
					sTraceOn = (environment_get_variable("XR_TLTRACE") == "1") ? IntType(1) : IntType(0);
				if (sTraceOn == 1)
				{
					IntType tf7 = file_text_open_append(prefix + "_tltrace.txt");
					if (tf7 > IntType(0))
					{
						VarType tlType = idVar(tl, type);
						StringType tlLine = "TLTRACE f=" + string(s_gmlFrame) + " i=" + string(i) + " id=" + string(tl) +
							" type=" + (is_undefined(tlType) ? "UNDEF" : string(tlType)) +
							" temp=" + (is_undefined(idVar(tl, temp)) ? "UNDEF" : (idVar(tl, temp) == null_ ? "null" : "set"));
						// S131diag2: for SCENERY tls dump the exact members the
						// case body touches, so the FATAL site is provable.
						if (!is_undefined(tlType) && tlType == e_tl_type_SCENERY && idVar(tl, temp) != null_ && !is_undefined(idVar(tl, temp)))
						{
							VarType scenD = idVar(idVar(tl, temp), scenery);
							tlLine = tlLine + " scenery=" + (is_undefined(scenD) ? "UNDEF" : (scenD == null_ ? "null" : string(scenD))) +
								" ready=" + (is_undefined(scenD) || scenD == null_ ? "n/a" : string(res_is_ready(scenD))) +
								" ssize=" + (is_undefined(idVar(idVar(tl, temp), scenery_size)) ? "UNDEF" : "set") +
								" bvb=" + (is_undefined(scenD) || scenD == null_ ? "n/a" : (is_undefined(idVar(scenD, block_vbuffer)) ? "UNDEF" : "set"));
						}
						file_text_write_string(tf7, tlLine);
						file_text_writeln(tf7);
						file_text_close(tf7);
					}
				}
			}
			// S78h TRACE: per-tl draw-loop progress (crash at the camera cut
			// frame ~174 - the last DRAW line before death names the tl).
			// S138h: XR_TLCENSUS=1 = log every draw of every frame with the
			// tl's type - the DLL-side dumps can't see the type, and the
			// blob's owner draw (texFor=145451) needs its identity + state
			// pinned to compare against native (issue #1).
			BoolType tlCensusOn = environment_get_variable("XR_TLCENSUS") == "1";
			if (tlCensusOn || (s_gmlFrame >= IntType(170) && s_gmlFrame <= IntType(210)) || (s_gmlFrame >= IntType(590) && s_gmlFrame <= IntType(610)))
			{
				IntType traceFile = file_text_open_append(prefix + "_tlcensus.txt");
				if (traceFile > IntType(0))
				{
					file_text_write_string(traceFile, "DRAW f=" + string(s_gmlFrame) + " i=" + string(i) + " id=" + string(tl) + " type=" + string(idVar(tl, type)));
					file_text_writeln(traceFile);
					file_text_close(traceFile);
				}
			}
			// S53c/S56: the whole per-tl draw state in ONE call + glow state.
			RealType glowF = IntType(0);
			if (idVar(tl, glow) > 0)
				glowF = IntType(1);
			RealType onlyGlowF = IntType(0);
			if (idVar(tl, only_render_glow) > 0)
			{
				// S88b: with the glow pass OFF (XFAWA_GLOW=0) the dll drops
				// onlyGlow draws - the Yo model's RIGHT HAND
				// (only_render_glow=true, glow=false) rendered NOTHING while
				// the left hand (only_render_glow=false) was fine. With no
				// glow pass to isolate it into, emit the tl as a NORMAL
				// draw: the base mesh is what the viewer should see.
				static RealType s_glowPassOn = -RealType(1);
				if (s_glowPassOn < RealType(0))
				{
					StringType eg = environment_get_variable("XFAWA_GLOW");
					s_glowPassOn = (eg == "0") ? RealType(0) : RealType(1);
				}
				if (s_glowPassOn > RealType(0))
					onlyGlowF = IntType(1);
			}
			// S138k FINAL PROBE: the blob quad's (tl 145451) complete state
			// per frame - raw values vs inherited vs the parent chain, plus
			// the matrix. The native reference = the SAME engine values at
			// the same marker; any divergence here = the XR flow's state bug.
			if (tl == IntType(145451))
			{
				MatrixType pm = idMat(tl, matrix_render);
				VarType parent = idVar(tl, parent);
				RealType rawA = -1, rawM = -1, inhA = -1, inhM = -1, parM = -2;
				// tl.value is a VARIANT member holding an array - idArr FATALs
				// ("expected Array, actual: Variant"); the pattern for those is
				// array_copy_1d(idVar(...)) (the same as the matrix at L199).
				ArrType tval = array_copy_1d(idVar(tl, value));
				rawA = tval.Value(e_value_ALPHA);
				rawM = tval.Value(e_value_MIX_PERCENT);
				inhA = idArr(tl, value_inherit).Value(e_value_ALPHA);
				inhM = idArr(tl, value_inherit).Value(e_value_MIX_PERCENT);
				if (parent != null_ && !is_undefined(parent))
					parM = idArr(parent, value_inherit).Value(e_value_MIX_PERCENT);
				// S138l: the shape texture = temp_get_shape_tex(TEXTURE_OBJ) -
				// if the texture obj is a CAMERA tl, the texture = its LIVE
				// render target (the picture-in-picture!). Log the chain.
				VarType texobj = temp_get_shape_texobj(ScopeAny(self), idArr(tl, value_inherit).Value(e_value_TEXTURE_OBJ));
				StringType texDesc = "null";
				if (texobj != null_ && !is_undefined(texobj))
					texDesc = "id=" + string(texobj) + " type=" + string(idVar(texobj, type));
				StringType st = "STATE145 f=" + string(s_gmlFrame) + " marker=" + string(global::_app->timeline_marker)
					+ " type=" + string(idVar(tl, type)) + " vis=" + string(idArr(tl, value_inherit).Value(e_value_VISIBLE))
					+ " rawA=" + string(rawA) + " inhA=" + string(inhA)
					+ " rawM=" + string(rawM) + " inhM=" + string(inhM) + " parentM=" + string(parM)
					+ " emis=" + string(idArr(tl, value_inherit).Value(e_value_EMISSIVE))
					+ " rgbAdd=" + string(idArr(tl, value_inherit).Value(e_value_RGB_ADD)) + " tex=" + texDesc
					+ " m=(" + string(pm.Real(IntType(12))) + "," + string(pm.Real(IntType(13))) + "," + string(pm.Real(IntType(14))) + ")"
					+ " mx=(" + string(pm.Real(IntType(0))) + "," + string(pm.Real(IntType(1))) + "," + string(pm.Real(IntType(2))) + ")"
					+ " my=(" + string(pm.Real(IntType(4))) + "," + string(pm.Real(IntType(5))) + "," + string(pm.Real(IntType(6))) + ")"
					+ " mz=(" + string(pm.Real(IntType(8))) + "," + string(pm.Real(IntType(9))) + "," + string(pm.Real(IntType(10))) + ")";
				IntType sf = file_text_open_append(prefix + "_state145.txt");
				if (sf > IntType(0))
				{
					file_text_write_string(sf, st);
					file_text_writeln(sf);
					file_text_close(sf);
				}
			}
			lib_xr_bridge_set_draw_state(clamp(idArr(tl, value_inherit).Value(e_value_ALPHA), IntType(0), IntType(1)), idArr(tl, value_inherit).Value(e_value_RGB_MUL), idArr(tl, value_inherit).Value(e_value_MIX_COLOR), idArr(tl, value_inherit).Value(e_value_MIX_PERCENT), idArr(tl, value_inherit).Value(e_value_EMISSIVE));
							// S83: per-draw color transforms (native uColorsExt block, shader_color_fog_lights)
							lib_xr_bridge_set_draw_colors_ext(
								idArr(tl, value_inherit).Value(e_value_RGB_ADD), idArr(tl, value_inherit).Value(e_value_RGB_SUB),
								idArr(tl, value_inherit).Value(e_value_HSB_ADD), idArr(tl, value_inherit).Value(e_value_HSB_SUB), idArr(tl, value_inherit).Value(e_value_HSB_MUL));
			lib_xr_bridge_set_draw_state_glow(glowF, onlyGlowF, idVar(tl, glow_texture), idArr(tl, value_inherit).Value(e_value_GLOW_COLOR));
			VarType t = idVar(tl, type);
			MatrixType m = idMat(tl, matrix_render);
			// S4: per-frame texture lookup. BODYPART is keyed per SHAPE inside
			// its vbuffer-map loop below; all other types by tl id here.
			if (t != e_tl_type_BODYPART)
				lib_xr_bridge_set_tex_for(tl);
			switch ((IntType)t)
			{
				case e_tl_type_BODYPART:
				{
					// S4i: native per-shape chain (render_world_model_part
					// L287-321), drawn in shape_list order (S56i: the map's
					// hash order drew the eyes BEFORE the skin and the skin
					// won the socket pixels - the pupils vanished).
					if (ds_exists(idInt(tl, model_shape_vbuffer_map), ds_type_map))
					{
						IntType shapeCount = IntType(0);
						if (idVar(tl, model_part) != null_ && ds_exists(idInt(idVar(tl, model_part), shape_list), ds_type_list))
							shapeCount = ds_list_size(idInt(idVar(tl, model_part), shape_list));
						for (IntType si = IntType(0); si < shapeCount; si++)
						{
							VarType shape = DsList(idInt(idVar(tl, model_part), shape_list)).Value(si);
							{
								// XR1CENSUS: the complete per-shape decision log.
								// EVERY guard verdict (the early continues AND the
								// vb guard) plus the vertex/index counts of the
								// mapped buffer, one line per shape - one run
								// answers why the character does not render.
								static int sCensus = 0;
								if (sCensus < 20000)
								{
									sCensus++;
									IntType hideL = idInt(idVar(tl, temp), model_shape_hide_list);
									BoolType cHidden = (hideL != null_ && ds_list_find_index(hideL, ObjType(obj_model_shape, shape)->description) > -IntType(1));
									RealType cAlpha = ObjType(obj_model_shape, shape)->color_alpha;
									BoolType cMoveReq = ObjType(obj_model_shape, shape)->move_required;
									ArrType cMptex = idArr(tl, model_part_shape_tex);
									BoolType cTexBound = (si <= cMptex.Size() - 1);
									VarType cMapVb = DsMap(idInt(tl, model_shape_vbuffer_map)).Value(shape);
									BoolType cMapVbNull = (cMapVb == null_);
									BoolType cMapVbEmpty = (!cMapVbNull ? vbuffer_is_empty(cMapVb) : false);
									BoolType cShapeOwnNull = (idVar(shape, vbuffer_default) == null_); // Variant member: idInt here FATALs (GetIntRef expects Integer)
									IntType cVerts = -1, cIdx = -1;
									if (!cMapVbNull)
									{
										VertexBuffer* cVbp = FindVertexBuffer(VarGetInt(cMapVb));
										if (cVbp)
										{
											cVerts = 0; cIdx = 0;
											for (const Mesh<>* cM : cVbp->meshes)
												if (cM) { cVerts += cM->numVertices; cIdx += cM->numIndices; }
										}
									}
									BoolType cDrawn = (!cMapVbNull && !cMapVbEmpty);
									IntType tfc = file_text_open_append(prefix + "_drawcensus.txt");
									if (tfc > IntType(0))
									{
										file_text_write_string(tfc, "CENSUS f=" + string(s_gmlFrame) + " tl=" + string(tl) + " si=" + string(si) + " sid=" + string(shape)
											+ " hidden=" + string(cHidden) + " alpha=" + string(cAlpha) + " moveReq=" + string(cMoveReq)
											+ " texBound=" + string(cTexBound) + " mapVbNull=" + string(cMapVbNull) + " mapVbEmpty=" + string(cMapVbEmpty)
											+ " shapeOwnNull=" + string(cShapeOwnNull) + " verts=" + string(cVerts) + " idx=" + string(cIdx)
											+ " DRAWN=" + string(cDrawn)
											+ " mT=" + string(m.Real(IntType(12))) + "," + string(m.Real(IntType(13))) + "," + string(m.Real(IntType(14)))
											+ " mScale=" + string(sqrt(m.Real(IntType(0)) * m.Real(IntType(0)) + m.Real(IntType(1)) * m.Real(IntType(1)) + m.Real(IntType(2)) * m.Real(IntType(2)))) + "," + string(sqrt(m.Real(IntType(4)) * m.Real(IntType(4)) + m.Real(IntType(5)) * m.Real(IntType(5)) + m.Real(IntType(6)) * m.Real(IntType(6)))) + "," + string(sqrt(m.Real(IntType(8)) * m.Real(IntType(8)) + m.Real(IntType(9)) * m.Real(IntType(9)) + m.Real(IntType(10)) * m.Real(IntType(10))))
											+ " val=" + string(idVar(tl, value).Value(e_value_SCA_X)) + "," + string(idVar(tl, value).Value(e_value_SCA_Y)) + "," + string(idVar(tl, value).Value(e_value_SCA_Z))
											+ " inhSCA=" + string(idArr(tl, value_inherit).Value(e_value_SCA_X)) + "," + string(idArr(tl, value_inherit).Value(e_value_SCA_Y)) + "," + string(idArr(tl, value_inherit).Value(e_value_SCA_Z))
											+ " arr0_15=" + string(idVar(tl, value).Value(IntType(0))) + "," + string(idVar(tl, value).Value(IntType(1))) + "," + string(idVar(tl, value).Value(IntType(2))) + "," + string(idVar(tl, value).Value(IntType(3))) + "," + string(idVar(tl, value).Value(IntType(4))) + "," + string(idVar(tl, value).Value(IntType(5))) + "," + string(idVar(tl, value).Value(IntType(6))) + "," + string(idVar(tl, value).Value(IntType(7))) + "," + string(idVar(tl, value).Value(IntType(8))) + "," + string(idVar(tl, value).Value(IntType(9))) + "," + string(idVar(tl, value).Value(IntType(10))) + "," + string(idVar(tl, value).Value(IntType(11))) + "," + string(idVar(tl, value).Value(IntType(12))) + "," + string(idVar(tl, value).Value(IntType(13))) + "," + string(idVar(tl, value).Value(IntType(14))) + "," + string(idVar(tl, value).Value(IntType(15))));
										file_text_writeln(tfc);
										file_text_close(tfc);
									}
								}
							}
							// XR1FIX: the four native render_world_model_part shape guards
							// (Gml_Scripts_51 render_world_model_part L255-277) - the bridge's
							// draw loop had NONE of them and drew shapes native SKIPS:
							// 1. the shape-hidden list (native skips shapes named in it);
							// 2. shape.color_alpha == 0 (native skips transparent shapes);
							// 3. the shape.move_required gate (bend/grip animation shapes
							//    only render when the part moves past their threshold);
							// 4. s >= array_length(model_part_shape_tex) (native skips shapes
							//    beyond the built texture array - drawing them textures them
							//    with whatever sprite the out-of-bounds read aliases).
							IntType xr1HideList = idInt(idVar(tl, temp), model_shape_hide_list);
							if (xr1HideList != null_ && ds_list_find_index(xr1HideList, ObjType(obj_model_shape, shape)->description) > -IntType(1))
								continue;
							if ((ObjType(obj_model_shape, shape)->color_alpha * IntType(1000)) == IntType(0))
								continue;
							if (ObjType(obj_model_shape, shape)->move_required)
							{
								if (!(abs(idVar(tl, value).Value(e_value_POS_X)) > ObjType(obj_model_shape, shape)->move_required_array.Value(X_) && abs(idVar(tl, value).Value(e_value_POS_Y)) > ObjType(obj_model_shape, shape)->move_required_array.Value(Y_) && abs(idVar(tl, value).Value(e_value_POS_Z)) > ObjType(obj_model_shape, shape)->move_required_array.Value(Z_)))
									continue;
							}
							ArrType xr1mptex = idArr(tl, model_part_shape_tex);
							if (si > xr1mptex.Size() - 1)
								continue;
							VarType vb = DsMap(idInt(tl, model_shape_vbuffer_map)).Value(shape);
							if (vb != null_ && !vbuffer_is_empty(vb))
							{
								IntType sid = shape;
								// S78h: per-shape trace - the last line before the
								// FATAL names the exact call.
								if ((s_gmlFrame >= IntType(170) && s_gmlFrame <= IntType(210)) || (s_gmlFrame >= IntType(590) && s_gmlFrame <= IntType(610)))
								{
									IntType tf2 = file_text_open_append(prefix + "_tlcensus.txt");
									if (tf2 > IntType(0))
									{
										file_text_write_string(tf2, "BSHAPE f=" + string(s_gmlFrame) + " i=" + string(i) + " si=" + string(si) + " sid=" + string(sid));
										file_text_writeln(tf2);
										file_text_close(tf2);
									}
								}
								MatrixType sm = xr_bridge_shape_matrix_at(tl, sid, si);
								// S83b FIX: native render_world_tl L260 passes
								// tlobject = self - EVERY shape of the part uses
								// shape.matrix * matrix_render(THIS tl). The S72
								// "Eyelid" replacement hack and the S83 per-shape
								// render_list scan (t == sid) both deviated: the
								// scan collided with unrelated instance ids (the
								// missing Yo right hand / paper sword / lights).
								MatrixType rm = matrix_multiply(sm, m);
								// S169c: the per-shape pose dump (the first 3 shapes
								// of the first 2 frames) - the ACTUAL shape-matrix
								// data the vbuffer draw consumes, to compare with
								// the frozen v0s (the stale-vb hypothesis).
								if (s_gmlFrame <= IntType(2))
								{
									static IntType sSmDump = 0;
									if (sSmDump < IntType(12))
									{
										sSmDump++;
										log({ "SM f=" + string(s_gmlFrame) + " tl=" + string(tl) + " sid=" + string(sid)
											+ " sm=[" + string(sm.Real(IntType(0))) + "," + string(sm.Real(IntType(1))) + "," + string(sm.Real(IntType(2))) + ","
											+ string(sm.Real(IntType(4))) + "," + string(sm.Real(IntType(5))) + "," + string(sm.Real(IntType(6))) + ","
											+ string(sm.Real(IntType(8))) + "," + string(sm.Real(IntType(9))) + "," + string(sm.Real(IntType(10))) + ","
											+ string(sm.Real(IntType(12))) + "," + string(sm.Real(IntType(13))) + "," + string(sm.Real(IntType(14))) + "]" });
									}
								}
								ArrType sflags = xr_bridge_shape_flags_at(tl, sid, si);
								if ((s_gmlFrame >= IntType(170) && s_gmlFrame <= IntType(210)) || (s_gmlFrame >= IntType(590) && s_gmlFrame <= IntType(610)))
								{
									IntType tf3 = file_text_open_append(prefix + "_tlcensus.txt");
									if (tf3 > IntType(0))
									{
										// S84: the right hand's draws land at x=-50..-195
										// during its 198-458 grip segment (10x scale +
										// wild offset) while the left hand stays put.
										// Dump sm (shape.matrix) and m (tl world) so the
										// f174-vs-f210 matrices can be diffed.
										StringType smv = "";
										StringType mv = "";
										for (IntType k = IntType(0); k < IntType(16); k++)
										{
											smv = smv + string(sm.Real(k)) + ",";
											mv = mv + string(m.Real(k)) + ",";
										}
										// S84b: the tl's OWN animated values + the parent
										// tl's world matrix - pins which level carries
										// the spurious 10x scale (the tl's value vs the
										// parent chain vs the bend composition).
										// S84b FIX: `value` is a VARIANT member - idArr
										// (GetArr) FATALs on it (the f173 crash); the
										// camera code's idVar(...).Value(...) pattern
										// is the correct accessor.
										VarType tval = idVar(tl, value);
										StringType vv = "";
										vv = vv + string(tval.Value(e_value_POS_X)) + "," + string(tval.Value(e_value_POS_Y)) + "," + string(tval.Value(e_value_POS_Z)) + ",";
										vv = vv + string(tval.Value(e_value_ROT_X)) + "," + string(tval.Value(e_value_ROT_Y)) + "," + string(tval.Value(e_value_ROT_Z)) + ",";
										vv = vv + string(tval.Value(e_value_SCA_X)) + "," + string(tval.Value(e_value_SCA_Y)) + "," + string(tval.Value(e_value_SCA_Z)) + ",";
										vv = vv + string(tval.Value(e_value_BEND_ANGLE_X)) + "," + string(tval.Value(e_value_BEND_ANGLE_Y)) + "," + string(tval.Value(e_value_BEND_ANGLE_Z));
										// S84c: walk the parent chain (6 levels) printing
										// each ancestor's id + world-matrix translation
										// + scale - finds the first level carrying the
										// spurious 10x scale with tl identities attached.
										StringType pv = "";
										VarType walk = idVar(tl, parent);
										for (IntType lvl = IntType(0); lvl < IntType(6); lvl++)
										{
											if (walk == null_ || walk == global::_app->id)
												break;
											MatrixType wmat = array_copy_1d(idVar(walk, matrix));
											RealType wsx = wmat.Real(IntType(0)) * wmat.Real(IntType(0)) + wmat.Real(IntType(1)) * wmat.Real(IntType(1)) + wmat.Real(IntType(2)) * wmat.Real(IntType(2));
											pv = pv + string(walk) + ":(" + string(wmat.Real(IntType(12))) + "," + string(wmat.Real(IntType(13))) + "," + string(wmat.Real(IntType(14))) + ")s" + string(sqrt(wsx)) + " ";
											walk = idVar(walk, parent);
										}
										file_text_write_string(tf3, "BFLAGS f=" + string(s_gmlFrame) + " i=" + string(i) + " si=" + string(si) + " sid=" + string(sid) + " sm=[" + smv + "] m=[" + mv + "] v=[" + vv + "] chain=[" + pv + "]");
										file_text_writeln(tf3);
										file_text_close(tf3);
									}
								}
								// S29+S35: per-shape tint/alpha (native L239-268).
								VarType _bcol = idArr(tl, value_inherit).Value(e_value_RGB_MUL);
								if (idVar(tl, temp) != null_ && idVar(idVar(tl, temp), model_use_blend_color) > 0)
									_bcol = color_multiply(_bcol, idVar(idVar(tl, temp), model_blend_color));
								lib_xr_bridge_set_draw_state(clamp(idArr(tl, value_inherit).Value(e_value_ALPHA) * sflags.Value(IntType(4)), IntType(0), IntType(1)), color_multiply(_bcol, sflags.Value(IntType(3))), idArr(tl, value_inherit).Value(e_value_MIX_COLOR), idArr(tl, value_inherit).Value(e_value_MIX_PERCENT), idArr(tl, value_inherit).Value(e_value_EMISSIVE));
								// S83: per-shape color transforms (same uColorsExt block)
								lib_xr_bridge_set_draw_colors_ext(
									idArr(tl, value_inherit).Value(e_value_RGB_ADD), idArr(tl, value_inherit).Value(e_value_RGB_SUB),
									idArr(tl, value_inherit).Value(e_value_HSB_ADD), idArr(tl, value_inherit).Value(e_value_HSB_SUB), idArr(tl, value_inherit).Value(e_value_HSB_MUL));
								lib_xr_bridge_set_draw_state_glow(glowF, onlyGlowF, idVar(tl, glow_texture), idArr(tl, value_inherit).Value(e_value_GLOW_COLOR));
								// S4j DIAG: the GML gated this on a bare `rs` that was
								// never declared anywhere (MI's uninitialized-as-0
								// made it always 0/always-on; the dll only records
								// at frame 900). Ported as an explicit 0.
								RealType diagFrame = IntType(0);
								if (diagFrame < IntType(3))
								{
									// S4j DIAG: matrix values at diag frame 900.
									lib_xr_bridge_diag_m(IntType(0), tl, IntType(0), IntType(0), IntType(0), IntType(0), IntType(0), IntType(0), IntType(0), IntType(0));
									lib_xr_bridge_diag_m(IntType(1), diagFrame, m.Real(IntType(0)), m.Real(IntType(1)), m.Real(IntType(2)), m.Real(IntType(3)), m.Real(IntType(4)), m.Real(IntType(5)), m.Real(IntType(6)), m.Real(IntType(7)));
									lib_xr_bridge_diag_m(IntType(2), diagFrame, m.Real(IntType(8)), m.Real(IntType(9)), m.Real(IntType(10)), m.Real(IntType(11)), m.Real(IntType(12)), m.Real(IntType(13)), m.Real(IntType(14)), m.Real(IntType(15)));
									lib_xr_bridge_diag_m(IntType(3), diagFrame, sm.Real(IntType(0)), sm.Real(IntType(1)), sm.Real(IntType(2)), sm.Real(IntType(3)), sm.Real(IntType(4)), sm.Real(IntType(5)), sm.Real(IntType(6)), sm.Real(IntType(7)));
									lib_xr_bridge_diag_m(IntType(4), diagFrame, sm.Real(IntType(8)), sm.Real(IntType(9)), sm.Real(IntType(10)), sm.Real(IntType(11)), sm.Real(IntType(12)), sm.Real(IntType(13)), sm.Real(IntType(14)), sm.Real(IntType(15)));
									lib_xr_bridge_diag_m(IntType(5), diagFrame, rm.Real(IntType(0)), rm.Real(IntType(1)), rm.Real(IntType(2)), rm.Real(IntType(3)), rm.Real(IntType(4)), rm.Real(IntType(5)), rm.Real(IntType(6)), rm.Real(IntType(7)));
									lib_xr_bridge_diag_m(IntType(6), diagFrame, rm.Real(IntType(8)), rm.Real(IntType(9)), rm.Real(IntType(10)), rm.Real(IntType(11)), rm.Real(IntType(12)), rm.Real(IntType(13)), rm.Real(IntType(14)), rm.Real(IntType(15)));
									lib_xr_bridge_diag_m(IntType(7), diagFrame, sflags.Value(IntType(0)), sflags.Value(IntType(1)), sflags.Value(IntType(2)), sid, IntType(0), IntType(0), IntType(0), IntType(0));
								}
								if (sflags.Value(IntType(0)) == IntType(1) && sflags.Value(IntType(1)))
								{
									RealType bd = IntType(60) * IntType(3);
									RealType bt = (mod(global::_app->background_time, bd)) * IntType(2);
									RealType offz = IntType(0);
									if (bt < bd)
										offz = ease("easeinoutquad", bt / bd) * IntType(2) - IntType(1);
									else
										offz = IntType(1) - ease("easeinoutquad", (bt - bd) / bd) * IntType(2);
									rm = matrix_multiply(rm, matrix_build(0.0, 0.0, offz, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0));
								}
								if (sflags.Value(IntType(0)) == IntType(1) && sflags.Value(IntType(2)))
								{
									// inline matrix_remove_rotation (strip rotation, keep scale)
									RealType xs = sqrt(rm.Real(IntType(0)) * rm.Real(IntType(0)) + rm.Real(IntType(1)) * rm.Real(IntType(1)) + rm.Real(IntType(2)) * rm.Real(IntType(2)));
									RealType ys = sqrt(rm.Real(IntType(4)) * rm.Real(IntType(4)) + rm.Real(IntType(5)) * rm.Real(IntType(5)) + rm.Real(IntType(6)) * rm.Real(IntType(6)));
									RealType zs = sqrt(rm.Real(IntType(8)) * rm.Real(IntType(8)) + rm.Real(IntType(9)) * rm.Real(IntType(9)) + rm.Real(IntType(10)) * rm.Real(IntType(10)));
									rm.Real(IntType(0)) = xs;
									rm.Real(IntType(1)) = IntType(0);
									rm.Real(IntType(2)) = IntType(0);
									rm.Real(IntType(4)) = IntType(0);
									rm.Real(IntType(5)) = ys;
									rm.Real(IntType(6)) = IntType(0);
									rm.Real(IntType(8)) = IntType(0);
									rm.Real(IntType(9)) = IntType(0);
									rm.Real(IntType(10)) = zs;
									RealType rotx = -point_zdirection(rm.Real(IntType(12)), rm.Real(IntType(13)), rm.Real(IntType(14)), global::proj_from.Real(X_), global::proj_from.Real(Y_), global::proj_from.Real(Z_));
									RealType rotz = IntType(90) + point_direction(rm.Real(IntType(12)), rm.Real(IntType(13)), global::proj_from.Real(X_), global::proj_from.Real(Y_));
									rm = matrix_multiply(matrix_build(0.0, 0.0, 0.0, rotx, 0.0, rotz, 1.0, 1.0, 1.0), rm);
								}
								// S92b: the matrix-spike catcher, REWRITTEN on direct
								// C++ file IO. The S92 version used file_text_open_append
								// and produced NO file (the exe-side GML file layer is
								// dead in the current build - the S84 _tlcensus.txt is
								// missing the same way) while the gate provably fired.
								// This dump catches the spiked draws in the act: the
								// full rm / m / sm, the tl's animated values, and the
								// per-ancestor scale walk.
								{
									static IntType sSpikeOn = -1;
									if (sSpikeOn == -1)
										sSpikeOn = (environment_get_variable("XFAWA_SPIKE") == "1" ? 1 : 0);
									if (sSpikeOn == 1)
									{
										RealType rxb = rm.Real(IntType(0)) * rm.Real(IntType(0)) + rm.Real(IntType(1)) * rm.Real(IntType(1)) + rm.Real(IntType(2)) * rm.Real(IntType(2));
										RealType ryb = rm.Real(IntType(4)) * rm.Real(IntType(4)) + rm.Real(IntType(5)) * rm.Real(IntType(5)) + rm.Real(IntType(6)) * rm.Real(IntType(6));
										RealType rzb = rm.Real(IntType(8)) * rm.Real(IntType(8)) + rm.Real(IntType(9)) * rm.Real(IntType(9)) + rm.Real(IntType(10)) * rm.Real(IntType(10));
										RealType rmax = rxb;
										if (ryb > rmax) rmax = ryb;
										if (rzb > rmax) rmax = rzb;
										if (rmax > IntType(1))
										{
											static std::ofstream sSpikeFile;
											static bool sSpikeOpen = false;
											if (!sSpikeOpen)
											{
												StringType spfx = environment_get_variable("XR_BRIDGE");
												if (spfx != "")
												{
													sSpikeFile.open(string(spfx).ToStdString() + "_spike.txt", std::ios::app);
													sSpikeOpen = sSpikeFile.is_open();
												}
											}
											if (sSpikeOpen)
											{
												sSpikeFile << "SPIKE f=" << (long long)s_gmlFrame << " tl=" << string(tl).ToStdString() << " sid=" << string(sid).ToStdString() << " basis=(" << sqrt(rxb) << "," << sqrt(ryb) << "," << sqrt(rzb) << ")\n";
												sSpikeFile << " rm=[";
												for (IntType k = IntType(0); k < IntType(16); k++)
													sSpikeFile << rm.Real(k) << (k < IntType(15) ? "," : "");
												sSpikeFile << "]\n m=[";
												for (IntType k = IntType(0); k < IntType(16); k++)
													sSpikeFile << m.Real(k) << (k < IntType(15) ? "," : "");
												sSpikeFile << "]\n sm=[";
												for (IntType k = IntType(0); k < IntType(16); k++)
													sSpikeFile << sm.Real(k) << (k < IntType(15) ? "," : "");
												VarType tval92 = idVar(tl, value);
												sSpikeFile << "]\n val[pos,rot,sca,bend]=[";
												for (IntType k = IntType(0); k < IntType(12); k++)
													sSpikeFile << string(tval92.Value(k)).ToStdString() << (k < IntType(11) ? "," : "");
												sSpikeFile << "]\n chain:";
												VarType walk92 = idVar(tl, parent);
												for (IntType lvl = IntType(0); lvl < IntType(8); lvl++)
												{
													if (walk92 == null_ || walk92 == global::_app->id)
														break;
													MatrixType wmat92 = array_copy_1d(idVar(walk92, matrix));
													RealType wxb = wmat92.Real(IntType(0)) * wmat92.Real(IntType(0)) + wmat92.Real(IntType(1)) * wmat92.Real(IntType(1)) + wmat92.Real(IntType(2)) * wmat92.Real(IntType(2));
													RealType wyb = wmat92.Real(IntType(4)) * wmat92.Real(IntType(4)) + wmat92.Real(IntType(5)) * wmat92.Real(IntType(5)) + wmat92.Real(IntType(6)) * wmat92.Real(IntType(6));
													RealType wzb = wmat92.Real(IntType(8)) * wmat92.Real(IntType(8)) + wmat92.Real(IntType(9)) * wmat92.Real(IntType(9)) + wmat92.Real(IntType(10)) * wmat92.Real(IntType(10));
													VarType wval92 = idVar(walk92, value);
													sSpikeFile << " [" << string(walk92).ToStdString() << " basis=(" << sqrt(wxb) << "," << sqrt(wyb) << "," << sqrt(wzb) << ") sca=(" << string(wval92.Value(e_value_SCA_X)).ToStdString() << "," << string(wval92.Value(e_value_SCA_Y)).ToStdString() << "," << string(wval92.Value(e_value_SCA_Z)).ToStdString() << ")]";
													walk92 = idVar(walk92, parent);
												}
												sSpikeFile << "\n";
												sSpikeFile.flush();
											}
										}
									}
								}
								lib_xr_bridge_set_matrix(rm.Real(IntType(0)), rm.Real(IntType(1)), rm.Real(IntType(2)), rm.Real(IntType(3)), rm.Real(IntType(4)), rm.Real(IntType(5)), rm.Real(IntType(6)), rm.Real(IntType(7)), rm.Real(IntType(8)), rm.Real(IntType(9)), rm.Real(IntType(10)), rm.Real(IntType(11)), rm.Real(IntType(12)), rm.Real(IntType(13)), rm.Real(IntType(14)), rm.Real(IntType(15)));
								// S89j: the elimination gate - XFAWA_SKIP_TF = a comma
								// list of shape ids (texFors); the matching shapes are
								// NOT drawn. The eye-stripe hunt: skip the suspect
								// shapes one family at a time and watch the stripes.
								{
									static IntType sSkipList = IntType(0);
									if (sSkipList == IntType(0))
									{
										StringType esk = environment_get_variable("XFAWA_SKIP_TF");
										if (esk != "" && esk != "-1")
										{
											sSkipList = ds_list_create();
											IntType cnt = 0;
											StringType cur = "";
											for (IntType ci = IntType(1); ci <= string_length(esk); ci++)
											{
												StringType ch = string_char_at(esk, ci);
												if (ch == ",")
												{
													if (cur != "") { ds_list_add({ sSkipList, real(cur) }); cnt++; cur = ""; }
												}
												else
													cur = cur + ch;
											}
											if (cur != "") { ds_list_add({ sSkipList, real(cur) }); cnt++; }
										}
									}
									if (sSkipList != IntType(0))
									{
										BoolType skip = false;
										for (IntType si = IntType(0); si < ds_list_size(sSkipList); si++)
											if (DsList(sSkipList).Value(si) == sid) { skip = true; break; }
										if (skip)
											break;
									}
								}
								// S130: the texture registry must be keyed per
								// (tl, shape), NOT per shape alone. Human
								// characters SHARE the model resource, so the
								// same obj_model_shape instance is drawn by
								// every character's bodypart tl (13 draws of
								// shape 25320 at f2288). The old raw-sid key
								// made the LAST registered character's skin
								// win for ALL of them (the yp86-skin character
								// rendered the default Steve skin). Mirror the
								// -(tl*16+k) composite convention with a
								// disjoint range: sid < 2^23, so
								// -(tl*2^23 + sid) never collides with
								// -(tl*16+k) or raw tl ids.
								lib_xr_bridge_set_tex_for(-(tl * IntType(8388608) + sid));
								// S163: isShape=1 (was 0) - the bodypart vbuffers
								// carry texture-space UVs ALREADY (the S4b note);
								// isShape=0 re-baked the UV rect on top = the
								// double transform into EMPTY atlas regions for
								// every standalone-skin character (the main
								// character's paged skin has the identity rect
								// and masked the bug). The "其他人物模型无贴图".
								lib_xr_bridge_draw_vbuffer(vb, -IntType(1), IntType(1));
							}
						}
					}
					break;
				}

				case e_tl_type_BLOCK:
				{
					// S168: the same diagnostic for the BLOCK tls (141844 /
					// 147167 never drew either - the other missing room pieces).
					static IntType sBlkLogOn = -1;
					if (sBlkLogOn < 0)
						sBlkLogOn = (environment_get_variable("XFAWA_SCENLOG") == "1") ? IntType(1) : IntType(0);
					if (sBlkLogOn == 1)
					{
						static std::ofstream sBlkLog;
						static bool sBlkOpen = false;
						if (!sBlkOpen)
						{
							StringType sp3 = environment_get_variable("XR_BRIDGE");
							if (sp3 != "")
							{
								sBlkLog.open(string(sp3).ToStdString() + "_scenlog.txt", std::ios::app);
								sBlkOpen = sBlkLog.is_open();
							}
						}
						if (sBlkOpen)
							sBlkLog << "BLK f=" << (long long)s_gmlFrame << " tl=" << string(tl).ToStdString()
								<< " temp=" << ((idVar(tl, temp) == null_) ? "NULL" : "OK") << "\n", sBlkLog.flush();
					}
					if (idVar(tl, temp) == null_)
						break;
					VarType res = idVar(tl, render_res_diffuse);
					VarType tintGrass = (res != null_ ? idVar(res, color_grass) : -1.0);
					VarType tintFoliage = (res != null_ ? idVar(res, color_foliage) : -1.0);
					VarType tintWater = (res != null_ ? idVar(res, color_water) : -1.0);
					// Native render_world_block(..., rotate=true, size): the block
					// vbuffer gets Translate(0, size.y * 16, 0) * RotateZ(90) first.
					VarType blockRepeat = (idVar(idVar(tl, temp), block_repeat_enable) > 0) ? idVar(idVar(tl, temp), block_repeat) : VarType(vec3(IntType(1)));
					m = matrix_multiply(matrix_create(point3D(IntType(0), blockRepeat.Value(Y_) * block_size_, IntType(0)), vec3(IntType(0), IntType(0), IntType(90)), vec3(IntType(1))), m);
					lib_xr_bridge_set_matrix(m.Real(IntType(0)), m.Real(IntType(1)), m.Real(IntType(2)), m.Real(IntType(3)), m.Real(IntType(4)), m.Real(IntType(5)), m.Real(IntType(6)), m.Real(IntType(7)), m.Real(IntType(8)), m.Real(IntType(9)), m.Real(IntType(10)), m.Real(IntType(11)), m.Real(IntType(12)), m.Real(IntType(13)), m.Real(IntType(14)), m.Real(IntType(15)));
					for (IntType d = IntType(0); d < IntType(3); d++)
					{
						for (IntType c = IntType(0); c < IntType(12); c++)
						{
							VarType vb = idVar(idVar(tl, temp), block_vbuffer)[d][c];
							if (vb == null_)
								continue;
							if (vbuffer_is_empty(vb))
								continue;
							VarType tint = -IntType(1);
							if (c == e_block_vbuffer_GRASS)
								tint = tintGrass;
							else
								if (c == e_block_vbuffer_FOLIAGE)
									tint = tintFoliage;
								else
									if (c == e_block_vbuffer_WATER)
										tint = tintWater;
									else
										if (c >= e_block_vbuffer_LEAVES_OAK && c <= e_block_vbuffer_LEAVES_MANGROVE)
											tint = tintFoliage;
							lib_xr_bridge_draw_vbuffer(vb, tint, IntType(0));
						}
					}
					break;
				}

				case e_tl_type_SCENERY:
				{
					// S168: the scenery-skip diagnostic - WHICH guard eats the
					// room (tl 141910 NEVER drew: the pure-black background +
					// the exposed legs the user reported as the "waist crack";
					// native renders the room as the dark foreground
					// occluder). XFAWA_SCENLOG=1, direct IO (the S92b pattern).
					static IntType sScenLogOn = -1;
					if (sScenLogOn < 0)
						sScenLogOn = (environment_get_variable("XFAWA_SCENLOG") == "1") ? IntType(1) : IntType(0);
					if (sScenLogOn == 1)
					{
						static std::ofstream sScenLog;
						static bool sScenOpen = false;
						if (!sScenOpen)
						{
							StringType sp2 = environment_get_variable("XR_BRIDGE");
							if (sp2 != "")
							{
								sScenLog.open(string(sp2).ToStdString() + "_scenlog.txt", std::ios::app);
								sScenOpen = sScenLog.is_open();
							}
						}
						if (sScenOpen)
						{
							sScenLog << "SCEN f=" << (long long)s_gmlFrame << " tl=" << string(tl).ToStdString();
							if (idVar(tl, temp) == null_)
								sScenLog << " temp=NULL";
							else
							{
								VarType scenD = idVar(idVar(tl, temp), scenery);
								sScenLog << " scen=" << string(scenD).ToStdString();
								if (!(scenD > IntType(0)))
									sScenLog << " NOT>0";
								else if (!res_is_ready(scenD))
									sScenLog << " NOT_READY";
								else
									sScenLog << " PASSED_GUARDS";
							}
							sScenLog << "\n";
							sScenLog.flush();
						}
					}
					if (idVar(tl, temp) == null_)
						break;
					// S131: native render_world_tl guards the scenery call with
					// `scenery > 0` (undefined/null both compare false) and
					// render_world_scenery adds `!idBool(scenery, ready)`. The
					// old `== null_` check let an UNDEFINED (resource not yet
					// ready) scenery through and the block_vbuffer index on the
					// undefined resource FATALed (marker 1365, tl 141910,
					// "Value() const on invalid type Undefined").
					VarType scen = idVar(idVar(tl, temp), scenery);
					if (!(scen > IntType(0)) || !res_is_ready(scen))
						break;
					// Native render_world_scenery -> render_world_block(..., rotate=true,
					// scenery_size): apply the same block-space transform.
					// S131: native reads scenery_size from the SCENERY RESOURCE
					// (render_world_scenery: idVec(scenery, scenery_size)), not
					// from the temp - the temp has no such member (ssize=UNDEF in
					// the TLTRACE dump). scenery_size is a VECTOR member, so the
					// access must go through idVec/GetVecRef - idVar FATALs with
					// "expected Variant, actual: Vector".
					VecType& scenerySize = idVec(scen, scenery_size);
					m = matrix_multiply(matrix_create(point3D(IntType(0), scenerySize.Value(Y_) * block_size_, IntType(0)), vec3(IntType(0), IntType(0), IntType(90)), vec3(IntType(1))), m);
					lib_xr_bridge_set_matrix(m.Real(IntType(0)), m.Real(IntType(1)), m.Real(IntType(2)), m.Real(IntType(3)), m.Real(IntType(4)), m.Real(IntType(5)), m.Real(IntType(6)), m.Real(IntType(7)), m.Real(IntType(8)), m.Real(IntType(9)), m.Real(IntType(10)), m.Real(IntType(11)), m.Real(IntType(12)), m.Real(IntType(13)), m.Real(IntType(14)), m.Real(IntType(15)));
					for (IntType d = IntType(0); d < IntType(3); d++)
					{
						for (IntType c = IntType(0); c < IntType(12); c++)
						{
							VarType vb = idVar(scen, block_vbuffer)[d][c];
							if (vb == null_ || is_undefined(vb))
								continue;
							if (vbuffer_is_empty(vb))
								continue;
							lib_xr_bridge_draw_vbuffer(vb, -IntType(1), IntType(0));
						}
					}
					break;
				}

				case e_tl_type_MODEL:
				{
					if (idVar(tl, temp) == null_ || idVar(idVar(tl, temp), model) == null_)
						break;
					lib_xr_bridge_set_matrix(m.Real(IntType(0)), m.Real(IntType(1)), m.Real(IntType(2)), m.Real(IntType(3)), m.Real(IntType(4)), m.Real(IntType(5)), m.Real(IntType(6)), m.Real(IntType(7)), m.Real(IntType(8)), m.Real(IntType(9)), m.Real(IntType(10)), m.Real(IntType(11)), m.Real(IntType(12)), m.Real(IntType(13)), m.Real(IntType(14)), m.Real(IntType(15)));
					for (IntType d = IntType(0); d < IntType(3); d++)
					{
						for (IntType c = IntType(0); c < IntType(12); c++)
						{
							VarType vb = idVar(idVar(idVar(tl, temp), model), block_vbuffer)[d][c];
							if (vb == null_)
								continue;
							if (vbuffer_is_empty(vb))
								continue;
							lib_xr_bridge_draw_vbuffer(vb, -IntType(1), IntType(0));
						}
					}
					// S4b: per-texture-name faces (native render_world_block_map).
					if (idInt(idVar(idVar(tl, temp), model), model_block_map) != null_ && ds_exists(idInt(idVar(idVar(tl, temp), model), model_block_map), ds_type_map))
					{
						IntType mi = IntType(0);
						VarType mk = ds_map_find_first(idInt(idVar(idVar(tl, temp), model), model_block_map));
						while (!is_undefined(mk) && mi < IntType(12))
						{
							VarType mvb = DsMap(idInt(idVar(idVar(tl, temp), model), model_block_map)).Value(mk);
							if (mvb != null_ && !vbuffer_is_empty(mvb))
							{
								lib_xr_bridge_set_tex_for(-(tl * IntType(16) + IntType(3) + mi));
								lib_xr_bridge_draw_vbuffer(mvb, -IntType(1), IntType(0));
							}
							mi++;
							mk = ds_map_find_next(idInt(idVar(idVar(tl, temp), model), model_block_map), mk);
						}
					}
					break;
				}

				case e_tl_type_ITEM:
				{
					// S56m DIAG: why do the Pupils Right/Left items never reach
					// the draw queue? Log every ITEM tl's state at frames 598-602.
					if (s_gmlFrame >= IntType(598) && s_gmlFrame <= IntType(602))
					{
						IntType df = file_text_open_append(environment_get_variable("XR_BRIDGE") + "\\_itemdiag.txt");
						if (df > IntType(0))
						{
							file_text_write_string(df, "f" + string(s_gmlFrame) + " id=" + string(tl) + " name=" + string(idVar(tl, name)) + " ivb=" + string(idVar(tl, item_vbuffer) != null_) + " temp=" + string(idVar(tl, temp) != null_) + " tvb=" + string(idVar(tl, temp) != null_ && idVar(idVar(tl, temp), item_vbuffer) != null_) + " vis=" + string(idArr(tl, value_inherit).Value(e_value_VISIBLE)) + " alpha=" + string(idArr(tl, value_inherit).Value(e_value_ALPHA)) + " mat=(" + string(m.Real(IntType(12))) + "," + string(m.Real(IntType(13))) + "," + string(m.Real(IntType(14))) + ")");
							file_text_writeln(df);
							file_text_close(df);
						}
					}
					// S4h: replicate render_world_item transforms in native order.
					// NOTE: the item's keyframed SCA flows through matrix_render
					// (tl_update_matrix) - the old S77 set_item_scale side channel
					// was removed (it applied the scale in the wrong frame with
					// MI-axis order on Y-up columns and leaked across draws).
					VarType vb = (idVar(tl, item_vbuffer) != null_ ? idVar(tl, item_vbuffer) : idVar(idVar(tl, temp), item_vbuffer));
					MatrixType im = m;
					VarType is3d = idVar(idVar(tl, temp), item_3d);
					if (idVar(idVar(tl, temp), item_face_camera) > 0)
					{
						RealType frotz = IntType(90) + point_direction(im.Real(IntType(12)), im.Real(IntType(13)), global::proj_from.Real(X_), global::proj_from.Real(Y_));
						MatrixType fm = matrix_multiply(matrix_build(-8.0, -0.5 * is3d, 0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0), matrix_build(8.0, 0.5 * is3d, 0.0, 0.0, 0.0, frotz, 1.0, 1.0, 1.0));
						im = matrix_multiply(fm, im);
					}
					if (idVar(idVar(tl, temp), item_spin) > 0)
					{
						RealType sd = IntType(60) * IntType(6);
						RealType soffz = (mod(global::_app->background_time, sd));
						MatrixType sm2 = matrix_multiply(matrix_build(-8.0, -0.5 * is3d, 0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0), matrix_build(8.0, 0.5 * is3d, 0.0, 0.0, 0.0, soffz, 1.0, 1.0, 1.0));
						im = matrix_multiply(sm2, im);
					}
					if (idVar(idVar(tl, temp), item_bounce) > 0)
					{
						RealType bd = IntType(60) * IntType(3);
						RealType bt = (mod(global::_app->background_time, bd)) * IntType(2);
						RealType offz = IntType(0);
						if (bt < bd)
							offz = ease("easeinoutquad", bt / bd) * IntType(2) - IntType(1);
						else
							offz = IntType(1) - ease("easeinoutquad", (bt - bd) / bd) * IntType(2);
						im = matrix_multiply(im, matrix_build(0.0, 0.0, offz, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0));
					}
					lib_xr_bridge_set_matrix(im.Real(IntType(0)), im.Real(IntType(1)), im.Real(IntType(2)), im.Real(IntType(3)), im.Real(IntType(4)), im.Real(IntType(5)), im.Real(IntType(6)), im.Real(IntType(7)), im.Real(IntType(8)), im.Real(IntType(9)), im.Real(IntType(10)), im.Real(IntType(11)), im.Real(IntType(12)), im.Real(IntType(13)), im.Real(IntType(14)), im.Real(IntType(15)));
					lib_xr_bridge_draw_vbuffer(vb, -IntType(1), IntType(0));
					break;
				}

				case e_tl_type_TEXT:
				{
					MatrixType tm = m;
					if (idVar(tl, temp) != null_ && idVar(idVar(tl, temp), text_face_camera) > 0)
					{
						RealType trotx = -point_zdirection(tm.Real(IntType(12)), tm.Real(IntType(13)), tm.Real(IntType(14)), global::proj_from.Real(X_), global::proj_from.Real(Y_), global::proj_from.Real(Z_));
						RealType trotz = IntType(90) + point_direction(tm.Real(IntType(12)), tm.Real(IntType(13)), global::proj_from.Real(X_), global::proj_from.Real(Y_));
						tm = matrix_multiply(matrix_build(0.0, 0.0, 0.0, trotx, 0.0, trotz, 1.0, 1.0, 1.0), tm);
					}
					if (idVar(tl, text_res) != null_ && !idBool(idVar(tl, text_res), font_minecraft))
					{
						RealType tsca = 8.0 / 48.0;
						tm = matrix_multiply(matrix_build(0.0, 0.0, 0.0, 0.0, 0.0, 0.0, tsca, 1.0, tsca), tm);
					}
					lib_xr_bridge_set_matrix(tm.Real(IntType(0)), tm.Real(IntType(1)), tm.Real(IntType(2)), tm.Real(IntType(3)), tm.Real(IntType(4)), tm.Real(IntType(5)), tm.Real(IntType(6)), tm.Real(IntType(7)), tm.Real(IntType(8)), tm.Real(IntType(9)), tm.Real(IntType(10)), tm.Real(IntType(11)), tm.Real(IntType(12)), tm.Real(IntType(13)), tm.Real(IntType(14)), tm.Real(IntType(15)));
					// text_vbuffer/text_texture are [fill, outline] ARRAYS;
					// native order: fill first, then the outline layer.
					if (idVar(tl, text_vbuffer).Value(IntType(0)) != null_ && !vbuffer_is_empty(idVar(tl, text_vbuffer).Value(IntType(0))))
					{
						lib_xr_bridge_set_tex_for(-(tl * IntType(16) + IntType(1)));
						lib_xr_bridge_draw_vbuffer(idVar(tl, text_vbuffer).Value(IntType(0)), -IntType(1), IntType(0));
					}
					if (idVar(tl, value).Value(e_value_TEXT_OUTLINE) > 0 && idVar(tl, text_vbuffer).Value(IntType(1)) != null_ && !vbuffer_is_empty(idVar(tl, text_vbuffer).Value(IntType(1))))
					{
						lib_xr_bridge_set_tex_for(-(tl * IntType(16) + IntType(2)));
						lib_xr_bridge_draw_vbuffer(idVar(tl, text_vbuffer).Value(IntType(1)), -IntType(1), IntType(0));
					}
					break;
				}

				case e_tl_type_PATH:
				{
					lib_xr_bridge_set_matrix(m.Real(IntType(0)), m.Real(IntType(1)), m.Real(IntType(2)), m.Real(IntType(3)), m.Real(IntType(4)), m.Real(IntType(5)), m.Real(IntType(6)), m.Real(IntType(7)), m.Real(IntType(8)), m.Real(IntType(9)), m.Real(IntType(10)), m.Real(IntType(11)), m.Real(IntType(12)), m.Real(IntType(13)), m.Real(IntType(14)), m.Real(IntType(15)));
					lib_xr_bridge_draw_vbuffer(idVar(tl, path_vbuffer), -IntType(1), IntType(0));
					break;
				}

				default:
				{
					// S83 DIAG: why same-named surface tl objects skip the draw
					if (s_gmlFrame >= IntType(174) && s_gmlFrame <= IntType(175))
					{
						VarType tmpv = idVar(tl, temp);
						VarType svb = (tmpv == null_) ? VarType(null_) : idVar(tmpv, shape_vbuffer);
						bool svbReal = (svb != null_ && !is_undefined(svb));
						bool svbEmpty = (svbReal && vbuffer_is_empty(svb));
						IntType tf4 = file_text_open_append(environment_get_variable("XR_BRIDGE") + "\\_tlcensus.txt");
						if (tf4 > IntType(0))
						{
							file_text_write_string(tf4, "SDEF f=" + string(s_gmlFrame) + " i=" + string(i) + " id=" + string(tl) + " type=" + string(idVar(tl, type)) + " name=" + string(idVar(tl, name)) + " temp=" + string(tmpv != null_) + " svbReal=" + string(svbReal) + " svbEmpty=" + string(svbEmpty));
							file_text_writeln(tf4);
							file_text_close(tf4);
						}
					}
					if (idVar(tl, temp) != null_ && !is_undefined(idVar(idVar(tl, temp), shape_vbuffer)))
					{
						// S138m: native parity for the default-case shape draw.
						// 1) An EMPTY shape vbuffer draws nothing in native
						//    (render_world_shape of a 0-vert vbuffer = no
						//    triangles) - the bridge drew the STALE cached
						//    verts instead (the S83-era "same-named surface
						//    objects skip the draw" note).
						if (vbuffer_is_empty(idVar(idVar(tl, temp), shape_vbuffer)))
							break;
						// 2) The texture: native temp_get_shape_tex with a
						// null TEXTURE_OBJ falls back to global::shape_texture
						// = texture_sprite(ID_spr_shape) (the default shape
						// sprite) - NOT the page texture the registry bound.
						// The bridge's page binding turned this quad black
						// (issue #1's final layer).
						if (idArr(tl, value_inherit).Value(e_value_TEXTURE_OBJ) == null_)
							lib_xr_bridge_reg_shape(tl * IntType(16) + IntType(1), ID_spr_shape);
						// S4h: render_world_shape applies face_camera ONLY for
						// SURFACE shapes (cubes/cylinders ignore it).
						if (idVar(idVar(tl, temp), type) == e_temp_type_SURFACE && idVar(idVar(tl, temp), shape_face_camera) > 0)
						{
							RealType srotx = -point_zdirection(m.Real(IntType(12)), m.Real(IntType(13)), m.Real(IntType(14)), global::proj_from.Real(X_), global::proj_from.Real(Y_), global::proj_from.Real(Z_));
							RealType srotz = IntType(90) + point_direction(m.Real(IntType(12)), m.Real(IntType(13)), global::proj_from.Real(X_), global::proj_from.Real(Y_));
							m = matrix_multiply(matrix_build(0.0, 0.0, 0.0, srotx, 0.0, srotz, 1.0, 1.0, 1.0), m);
						}
						lib_xr_bridge_set_matrix(m.Real(IntType(0)), m.Real(IntType(1)), m.Real(IntType(2)), m.Real(IntType(3)), m.Real(IntType(4)), m.Real(IntType(5)), m.Real(IntType(6)), m.Real(IntType(7)), m.Real(IntType(8)), m.Real(IntType(9)), m.Real(IntType(10)), m.Real(IntType(11)), m.Real(IntType(12)), m.Real(IntType(13)), m.Real(IntType(14)), m.Real(IntType(15)));
						lib_xr_bridge_draw_vbuffer(idVar(idVar(tl, temp), shape_vbuffer), -IntType(1), IntType(0));
					}
					break;
				}
			}

		}
		// S133: native always draws the ground after the depth<0 pass even
		// when no tl reaches depth>=0 - cover that edge case here.
		if (!sGroundDrawn)
		{
			sGroundDrawn = true;
			XrBridgeDrawGround();
		}
		if (profOn) { s_profDraw += current_time() - pt; pt = current_time(); }
		VarType ms = lib_xr_bridge_end_frame();
		if (profOn) { s_profEnd += current_time() - pt; pt = current_time(); }
		global::_app->xr_bridge_did_render = (ms > IntType(0));
		if (profOn)
		{
			s_profN += IntType(1);
			// S164: log EVERY frame (the 36-frame exports never reached the
			// old every-60 threshold - the exe-side time breakdown was never
			// measured; the wall is ~55s/frame vs the dll's ~0.3s and the
			// 54.7s gap is unaccounted for).
			if (mod(s_profN, IntType(1)) == IntType(0))
			{
				log({ "xrprof n=" + string(s_profN) + " text=" + string(s_profText) + " reg=" + string(s_profReg) + " draw=" + string(s_profDraw) + " end=" + string(s_profEnd) });
				s_profText = IntType(0);
				s_profReg = IntType(0);
				s_profDraw = IntType(0);
				s_profEnd = IntType(0);
			}
		}
		return global::_app->xr_bridge_did_render;
	}

	// S116: finalize at explicit safe points in export_update. A close is
	// handled before another frame is encoded; XR_AUTO_STOP is handled only
	// after movie_frame has consumed the pixels produced by end_frame above.
	// Keep bypassing export_done_movie: its render_free() suspends D3D first.
	RealType xr_bridge_finish(BoolType frameEncoded)
	{
		if (s_xrCloseFinalize)
		{
			s_xrCloseFinalize = false;
			log({ "==============================================" });
			log({ "检测到导出期间关闭窗口(第 " + string(s_gmlFrame) + " 帧),正在中断导出。" });
			log({ "MP4 已正常收尾(编码器已写入文件尾),文件可直接播放。" });
			log({ "==============================================" });
			movie_done();
			PostQuitMessage(0);
			return IntType(1);
		}

		if (frameEncoded)
		{
			static RealType s_autoStop = -RealType(1);
			if (s_autoStop < RealType(0))
			{
				StringType estop = environment_get_variable("XR_AUTO_STOP");
				s_autoStop = (estop == "" || estop == "-1") ? RealType(0) : real(estop);
			}
			if (s_autoStop > RealType(0) && s_gmlFrame >= s_autoStop)
			{
				log({ "==============================================" });
				log({ "按照环境变量 XR_AUTO_STOP=" + string(s_autoStop) + " 的要求,已在第 " + string(s_gmlFrame) + " 帧中断导出。" });
				log({ "MP4 已正常收尾(编码器已写入文件尾),文件可直接播放。" });
				log({ "==============================================" });
				movie_done();
				PostQuitMessage(0);
				return IntType(1);
			}
		}
		// S178: the pacing fix done RIGHT. The S170's return 1 broke MI's
		// export flow: export_update returned before exportmovie_frame++
		// (L915), the marker froze at the start marker, updatevalues went
		// false every frame (ANIMUA upd=0), and the SAME frame was
		// re-rendered - everything static. Now: return 0 (the flow
		// continues, MI's frame++ runs ONCE per rendered frame) and the
		// bridge sets the counter to its own render count, keeping the
		// marker exactly 1/fps per rendered frame.
		global::_app->exportmovie_frame = (RealType)(s_gmlFrame - 1);
		return IntType(0);
	}

	// S52c: O(1) shape matrix lookup (GML xr_bridge_shape_matrix_at).
	// Returns shape_list[si] when its instance id matches sid; identity when
	// the part/shape/matrix is absent.
	static MatrixType xr_bridge_shape_matrix_at(const VarType& tl, const VarType& sid, const VarType& si)
	{
		if (idVar(tl, model_part) == null_)
			return Matrix::Identity();
		if (ds_exists(idInt(idVar(tl, model_part), shape_list), ds_type_list))
		{
			VarType list = idInt(idVar(tl, model_part), shape_list);
			IntType n = ds_list_size(list);
			if (si >= IntType(0) && si < n)
			{
				VarType shape = DsList(list).Value(si);
				if (shape == sid && !is_undefined(idVar(shape, matrix)))
					return idVar(shape, matrix);
			}
		}
		return Matrix::Identity();
	}

	// S4i DIAG helper: per-shape flags for the native transform chain.
	// [found, item_bounce, face_camera, color_blend, color_alpha].
	static ArrType xr_bridge_shape_flags_at(const VarType& tl, const VarType& sid, const VarType& si)
	{
		ArrType res = ArrType::From({ IntType(0), IntType(0), IntType(0), c_white, IntType(1) });
		if (idVar(tl, model_part) == null_)
			return res;
		if (ds_exists(idInt(idVar(tl, model_part), shape_list), ds_type_list))
		{
			VarType list = idInt(idVar(tl, model_part), shape_list);
			IntType n = ds_list_size(list);
			if (si >= IntType(0) && si < n)
			{
				VarType shape = DsList(list).Value(si);
				if (shape == sid)
				{
					res[0] = IntType(1);
					res[1] = idVar(shape, item_bounce);
					res[2] = idVar(shape, face_camera);
					res[3] = idVar(shape, color_blend);
					res[4] = idVar(shape, color_alpha);
				}
			}
		}
		return res;
	}

	// ==== S4b: per-frame per-type texture registration (GML L619-800) ====
	// Resolves each tl's texture exactly like the native render pass and
	// registers it into the DLL's per-item map. Paged sprites register page +
	// uvRect (loader-side); standalone sprites their own texture; ITEM sheets
	// register the source PNG (S56w - the GM mirror is blank in the
	// integration, so every capture route produced white = the white pupils).
	static void xr_bridge_register_textures(ScopeAny self)
	{
		for (IntType ri = IntType(0); ri < ds_list_size(global::render_list); ri++)
		{
			VarType rtl = DsList(global::render_list).Value(ri);
			if (rtl == global::_app->timeline_camera)
				continue;
			VarType rt = idVar(rtl, type);
			if (rt == e_tl_type_BODYPART)
			{
				// XR1VB: the bridge replaced the native render entry, so the
				// per-tl shape vbuffers (built by tl_update_model_shape when
				// the native pipeline renders the tl) never come into
				// existence - the giant character's shapes have NO
				// model_shape_vbuffer_map entries (diag state=0, 553/553
				// shapes) and draw nothing: the whole character was the
				// black spot. Build on demand - the same compensation class
				// as S33's manual render_update_text/item calls.
				BoolType vbMapOk = ds_exists(idInt(rtl, model_shape_vbuffer_map), ds_type_map);
				{
					// XR1VB DIAG: log the guard's own reading for every
					// BODYPART tl (first 40) - the 8cea9f1f run showed
					// 3 builds but 553/553 diag state=0, an apparent
					// contradiction between this guard and the shape diag.
					static int sVbChecks = 0;
					if (sVbChecks < 40)
					{
						sVbChecks++;
						IntType tfvc = file_text_open_append(environment_get_variable("XR_BRIDGE") + "_vbcheck.txt");
						if (tfvc > IntType(0))
						{
							file_text_write_string(tfvc, "VBCHECK rtl=" + string(rtl) + " mapOk=" + string(vbMapOk) + " size=" + string(ds_map_size(idInt(rtl, model_shape_vbuffer_map))) + " mpNull=" + string(idVar(rtl, model_part) == null_));
							file_text_writeln(tfvc);
							file_text_close(tfvc);
						}
					}
				}
				// XR1VB2: a NON-empty map can still hold EMPTY buffers (the
				// planks family: mapVbEmpty=1 verts=0 in the census while
				// native draws them) - the fill ran before the shape meshes
				// were ready. Rebuild when the FIRST mapped buffer is empty.
				BoolType vbAnyEmpty = false;
				if (vbMapOk && ds_map_size(idInt(rtl, model_shape_vbuffer_map)) > IntType(0))
				{
					VarType firstKey = ds_map_find_first(idInt(rtl, model_shape_vbuffer_map));
					if (!is_undefined(firstKey))
					{
						VarType firstVb = DsMap(idInt(rtl, model_shape_vbuffer_map)).Value(firstKey);
						vbAnyEmpty = (firstVb == null_) || vbuffer_is_empty(firstVb);
					}
				}
				if (!vbMapOk || ds_map_size(idInt(rtl, model_shape_vbuffer_map)) == IntType(0) || vbAnyEmpty)
				{
					tl_update_model_shape(ScopeAny(VarGetInt(rtl)), true);
					IntType tfvb = file_text_open_append(environment_get_variable("XR_BRIDGE") + "_vbbuild.txt");
					if (tfvb > IntType(0))
					{
						file_text_write_string(tfvb, "VBUILD rtl=" + string(rtl));
						file_text_writeln(tfvb);
						file_text_close(tfvb);
					}
				}
				if (idVar(rtl, model_part) != null_ && ds_exists(idInt(idVar(rtl, model_part), shape_list), ds_type_list))
				{
					ArrType mptex = idArr(rtl, model_part_shape_tex); // ARRAY_t member: idVar (variant ref) would FATAL here
					// XR1RUTR: the texture array is built lazily by the NATIVE
					// render path (render_update_tl_resource - the nativeshape
					// log: "RUTR enter tl=... arrlen=0" -> "RUTR built arrlen=2").
					// The bridge replaced that path, so tls whose array was never
					// built (the GIANT character's - 146446/146460/146474 were
					// absent from the registration log entirely) got NO texture
					// registration while their shapes still drew = the wrong-
					// content character. Build on demand, exactly like native.
					if (mptex.Size() == 0)
					{
						render_update_tl_resource(ScopeAny(VarGetInt(rtl)));
						mptex = idArr(rtl, model_part_shape_tex);
					}
					if (mptex.Size() > 0)
					{
						VarType shlist = idInt(idVar(rtl, model_part), shape_list);
						IntType shapeCount = ds_list_size(shlist);
			// XR1FIX: bound by the built texture array - native's
			// render_world_model_part skips shapes with s >=
			// array_length(model_part_shape_tex); registering past the end
			// reads aliasing memory and binds wrong textures.
			if (mptex.Size() < shapeCount)
				shapeCount = mptex.Size();
						for (IntType rs2 = IntType(0); rs2 < shapeCount; rs2++)
						{
							VarType shapeH = DsList(shlist).Value(rs2);
							VarType rspr = mptex[rs2];
							// S130: register under the (tl, shape) composite key
							// (see the draw-site comment in xr_bridge_frame).
							// The raw shapeH key let bodypart tls that SHARE a
							// model's shape instance overwrite each other's
							// skin registration (last writer won -> the yp86
							// character rendered the default Steve skin).
							// XR1FIX: model_part_shape_tex holds TEXTURE ids (texture_create results).
							// Native binds them as raw D3D SRV ids; resolve through the texture
							// path, NOT FindSprite (the asset-id space hits unrelated paged
							// sprites - the giant character's limbs sampled a transparent black
							// page region and alpha-discarded to the background = the black spot).
							// XR1TEX: log the registration call from exe side
							{
								static int xr1fCalls = 0;
								if (xr1fCalls < 40) {
									xr1fCalls++;
									// S138o: prefix lives in the frame function's scope;
									// this block runs in xr_bridge_register_textures -
									// use the env path directly (the same XR_BRIDGE).
									IntType tf = file_text_open_append(environment_get_variable("XR_BRIDGE") + "\\_texreg.txt");
									if (tf > IntType(0)) {
										file_text_write_string(tf, "FRAME_REG rtl=" + string(rtl) + " shapeH=" + string(shapeH) + " rspr=" + string(rspr) + " key=" + string(-(rtl * IntType(8388608) + shapeH)) + " rspr>0=" + string(rspr > IntType(0)));
										file_text_writeln(tf);
										file_text_close(tf);
									}
								}
							}
							if (rspr > IntType(0))
							{
								// S172b: the model-texture SRV-miss fallback. The
								// model textures = texture_create results (the GM
								// runtime SRV id space) - NOT the MI Texture
								// instances in d3dIdSRVMap => the dll's reg_texture
								// bails ("SRV not in d3dIdSRVMap", 42 shapes at
								// mk1494) => the dll draws the GRAY fallback = the
								// "untextured figure" the user saw. Fix: rasterize
								// the texture via a temp surface, bake a sprite
								// (cached per texture id - once per session),
								// register THAT.
								// S172c: the rasterize is UNCONDITIONAL for this
								// array - the dll is GL and CANNOT bind a D3D SRV
								// (its reg_texture bails on every raw texture id);
								// the exe's d3dIdSRVMap contains-check was the wrong
								// detector (a different map from the dll's bail).
								if (true)
								{
									static std::map<IntType, IntType> sTexSpriteCache;
									auto it = sTexSpriteCache.find((IntType)rspr);
									if (it != sTexSpriteCache.end())
										rspr = it->second;
									else
									{
										// S183: bake the sprite at the NATIVE TEXTURE'S EXACT pixel dimensions. The shape vbuffers
										// carry ABSOLUTE UVs normalized by the shape's texture_size (= the FULL texture object
										// native binds: texture_create_square = the whole PNG), so the bound texture must have
										// the SAME dimensions. The S172e alpha-footprint crop shrank the sprite whenever the PNG
										// had transparent margins - the [0,1] UV space got compressed by (W/sw, H/sh) and every
										// face sampled a scaled-up wrong region ("the whole image shows on the texture").
										// Resolve the true dimensions from the D3D texture desc (the exe is D3D11;
										// texture_width() resolves the SPRITE id space and is wrong for these raw
										// texture_create ids). No crop, no scan.
										RealType tw183 = 0, th183 = 0;
										{
											ID3D11ShaderResourceView* srv183 = Texture::d3dIdSRVMap.value((IntType)rspr, nullptr);
											if (srv183)
											{
												ID3D11Resource* res183 = nullptr;
												srv183->GetResource(&res183);
												ID3D11Texture2D* tex2d183 = nullptr;
												if (res183)
												{
													res183->QueryInterface(IID_ID3D11Texture2D, (void**)&tex2d183);
													res183->Release();
												}
												if (tex2d183)
												{
													D3D11_TEXTURE2D_DESC desc183;
													tex2d183->GetDesc(&desc183);
													tw183 = (RealType)desc183.Width;
													th183 = (RealType)desc183.Height;
													tex2d183->Release();
												}
											}
										}
										if (tw183 < RealType(1) || th183 < RealType(1)) { tw183 = RealType(256); th183 = RealType(256); }
										VarType surf = surface_create((IntType)tw183, (IntType)th183);
										surface_set_target(surf);
										draw_clear_alpha(c_black, 0.0);
										draw_texture({ rspr, IntType(0), IntType(0) });
										surface_reset_target();
										StringType tmpf = environment_get_variable("XR_BRIDGE") + "\\_mtex_" + string(rspr) + ".png";
										surface_save((IntType)surf, tmpf);
										surface_free(surf);
										VarType spr = sprite_add(tmpf, IntType(0), false, false, IntType(0), IntType(0));
										if (spr > IntType(0))
										{
											sTexSpriteCache[(IntType)rspr] = (IntType)spr;
											rspr = spr;
										}
									}
								}
								// S172d: reg_SHAPE, not reg_texture. The dll = GL: it
								// can never resolve a D3D SRV id (the reg_texture
								// path = id-only, no pixels = the permanent bail);
								// reg_shape uploads the sprite's PIXELS (the proven
								// S56/S163 path) and registers with the uvRect.
								lib_xr_bridge_reg_shape(-(rtl * IntType(8388608) + shapeH), rspr);
							}
							// S4c DIAG: per-shape vbuffer state (DLL-side, frame 900).
							RealType dvb = -IntType(1);
							RealType dst = IntType(0);
							if (ds_exists(idInt(rtl, model_shape_vbuffer_map), ds_type_map))
							{
								VarType dmv = DsMap(idInt(rtl, model_shape_vbuffer_map)).Value(string(shapeH));
								if (!is_undefined(dmv))
								{
									if (dmv == null_)
										dst = IntType(1);
									else
										if (vbuffer_is_empty(dmv))
											dst = IntType(2);
										else
										{
											dst = IntType(3);
											dvb = dmv;
										}
								}
							}
							lib_xr_bridge_diag_shape(rtl, rs2, dvb, dst);
						}
					}
				}
			}
			else
				if (rt == e_tl_type_BLOCK || rt == e_tl_type_SCENERY)
				{
					VarType bres = idVar(rtl, render_res_diffuse);
					if (bres == null_ || !res_is_ready(bres))
						bres = global::mc_res;
					VarType bspr = idInt(bres, block_sheet_texture);
					if (bspr > IntType(0) && sprite_exists(bspr))
						lib_xr_bridge_reg_shape(rtl, bspr);
				}
				else
					if (rt == e_tl_type_ITEM)
					{
						VarType ires = idVar(rtl, item_res);
						if (ires == null_ || !res_is_ready(ires))
							ires = global::mc_res;
						if (idInt(ires, item_sheet_texture) != null_)
						{
							// S56w: register the item sheet DIRECTLY FROM ITS PNG
							// FILE (the GM texture-page mirror is blank).
							// S78r: the draw rect must be IDENTITY (0,0,1,1) -
							// the item mesh's baked UVs are already SHEET-ABSOLUTE
							// (render_generate_item bakes t = slottex..slottex +
							// 1/16; measured f597 d2 rawUV=(0.3125,0)..(0.375,0)
							// = cell 5) and the texture = the whole sheet PNG,
							// so the dll bake (final = ux + raw*uw) must pass
							// them through untouched. The S57 inverse rect
							// (-col,-row,gwid,ghei) mapped the cell UVs onto
							// [0,1] = the whole 16x16 sheet (the stripe noise
							// over the eye whites); S78p's cell rect assumed
							// 0..1 mesh UVs and would squeeze the design into
							// 1/256 of the sheet (never deployed, also wrong).
							BoolType ok = lib_xr_bridge_reg_png(rtl, global::_app->project_folder + "/" + string(idVar(ires, filename)), RealType(0), RealType(0), RealType(1), RealType(1));
							if (!ok)
							{
								VarType ispr = idInt(ires, item_sheet_texture);
								if (ispr > IntType(0) && sprite_exists(ispr))
									lib_xr_bridge_reg_shape(rtl, ispr);
							}
						}
						else
						{
							VarType ispr = idVar(ires, texture);
							if (ispr > IntType(0) && sprite_exists(ispr))
								lib_xr_bridge_reg_shape_force(rtl, ispr);
						}
					}
					else
						if (rt == e_tl_type_TEXT)
						{
							// S32: text textures are fresh sprites per render -
							// force-upload (the S30 texture-id detour resolved
							// garbage = blank paper).
							for (IntType ti = IntType(0); ti < IntType(2); ti++)
							{
								VarType tspr = idVar(rtl, text_texture).Value(ti);
								if (tspr > IntType(0) && sprite_exists(tspr))
									lib_xr_bridge_reg_shape_force(-(rtl * IntType(16) + IntType(1) + ti), tspr);
							}
						}
						else
							if (rt == e_tl_type_MODEL)
							{
								if (idVar(rtl, temp) != null_ && idVar(idVar(rtl, temp), model) != null_)
								{
									VarType mres = idArr(rtl, value_inherit).Value(e_value_TEXTURE_OBJ);
									if (mres == null_)
										mres = idVar(idVar(rtl, temp), model_tex);
									if (mres == null_ || idInt(mres, block_sheet_texture) == null_)
										mres = global::mc_res;
									VarType mspr = idInt(mres, block_sheet_texture);
									if (mspr > IntType(0) && sprite_exists(mspr))
										lib_xr_bridge_reg_shape(rtl, mspr);
									if (idInt(idVar(idVar(rtl, temp), model), model_block_map) != null_ && ds_exists(idInt(idVar(idVar(rtl, temp), model), model_block_map), ds_type_map))
									{
										IntType mi = IntType(0);
										VarType mk = ds_map_find_first(idInt(idVar(idVar(rtl, temp), model), model_block_map));
										while (!is_undefined(mk) && mi < IntType(12))
										{
											VarType mtex = -IntType(1);
											withOne (Object, mres, self->id)
												mtex = res_get_model_texture(self, mk);
											if (mtex > IntType(0) && sprite_exists(mtex))
												lib_xr_bridge_reg_shape(-(rtl * IntType(16) + IntType(3) + mi), mtex);
											mi++;
											mk = ds_map_find_next(idInt(idVar(idVar(rtl, temp), model), model_block_map), mk);
										}
									}
								}
							}
							else
								if (rt == e_tl_type_PATH)
								{
									VarType ptex = ID_spr_shape;
									if (idArr(rtl, value_inherit).Value(e_value_TEXTURE_OBJ) != null_)
										ptex = idVar(idArr(rtl, value_inherit).Value(e_value_TEXTURE_OBJ), texture);
									if (ptex > IntType(0) && sprite_exists(ptex))
										lib_xr_bridge_reg_shape(rtl, ptex);
								}
								else
								{
									// Shapes (cube/cylinder/...): native default case.
									if (idVar(rtl, temp) != null_)
									{
										VarType stexobj = idArr(rtl, value_inherit).Value(e_value_TEXTURE_OBJ);
										VarType stex = -IntType(1);
										withOne (Object, idVar(rtl, temp), self->id)
											stex = temp_get_shape_tex(temp_get_shape_texobj(self, stexobj));
										// S83 DIAG: what did the chain resolve for the
										// same-named surface shapes (the black 16x16 cells)?
										if (s_gmlFrame >= IntType(174) && s_gmlFrame <= IntType(175))
										{
											StringType regPrefix = environment_get_variable("XR_BRIDGE");
											IntType tf5 = file_text_open_append(regPrefix + "_tlcensus.txt");
											if (tf5 > IntType(0))
											{
												file_text_write_string(tf5, "SREG f=" + string(s_gmlFrame) + " id=" + string(rtl) + " stex=" + string(stex) + " exists=" + string(sprite_exists(stex)) + " w=" + string(sprite_get_width(stex)) + " h=" + string(sprite_get_height(stex)));
												file_text_writeln(tf5);
												file_text_close(tf5);
											}
										}
										if (stex > IntType(0) && sprite_exists(stex))
											lib_xr_bridge_reg_shape(rtl, stex);
									}
								}
		}
	}
}


