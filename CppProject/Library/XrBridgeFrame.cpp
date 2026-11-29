// XrBridgeFrame.cpp - S75: the bridge frame logic PROMOTED to hand-maintained C++.
// Extracted verbatim from the CppGen output of xr_bridge_frame.gml with STR(n)
// inlined. Edit HERE - CppGen no longer owns this code (the .gml is deleted).
#include "Generated/Scripts.hpp"
namespace CppProject
{
	RealType xr_bridge_frame()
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
		global::_app->xr_gml_frame += IntType(1);
		if (global::_app->xr_bridge_ready != IntType(1))
		{
			VarType r = lib_xr_bridge_init(global::_app->project_video_width, global::_app->project_video_height, prefix);
			if (r <= IntType(0))
			{
				log({ "XR bridge init failed" });
				global::_app->xr_bridge_ready = IntType(0);
				global::_app->xr_bridge_did_render = false;
				return IntType(0);
			}
			global::_app->xr_bridge_ready = IntType(1);
			log({ "XR bridge init ok", string(global::_app->project_video_width) + "x" + string(global::_app->project_video_height) });
			global::_app->xr_item_sheet_cap = ds_map_create();
			global::_app->xr_item_sheet_reg = ds_map_create();
			lib_xr_bridge_auto_tex();
		}
		BoolType profOn = (environment_get_variable("XR_FRAME_PROF") == "1");
		IntType pt = IntType(0);
			VecType to = point3D_mul_matrix(point3D(IntType(0), IntType(1), IntType(0)), cm);
			lib_xr_bridge_begin_frame(max({ IntType(1), ObjType(obj_timeline, global::_app->timeline_camera)->value.Value(e_value_CAM_FOV) }), ObjType(obj_timeline, global::_app->timeline_camera)->world_pos.Value(X_), ObjType(obj_timeline, global::_app->timeline_camera)->world_pos.Value(Y_), ObjType(obj_timeline, global::_app->timeline_camera)->world_pos.Value(Z_), to.Real(X_), to.Real(Y_), to.Real(Z_), cm.Value(IntType(8)), cm.Value(IntType(9)), cm.Value(IntType(10)));
		}
		lib_xr_bridge_set_bg(global::_app->background_sky_color);
		if (global::_app->background_image_show > 0 && global::_app->background_image != null_ && global::_app->background_image_type == "image")
			lib_xr_bridge_set_bg_image(idVar(global::_app->background_image, texture));
		for (IntType i = IntType(0); i < ds_list_size(global::render_list); i++)
		{
			VarType tl = DsList(global::render_list).Value(i);
			if (tl == global::_app->timeline_camera)
				continue;
			if (global::_app->xr_gml_frame == IntType(600))
			{
				IntType df2 = file_text_open_append(prefix + "_tlcensus.txt");
				if (df2 > IntType(0))
				{
					file_text_write_string(df2, "i=" + string(i) + " id=" + string(tl) + " name=" + string(idVar(tl, name)) + " type=" + string(idVar(tl, type)) + " depth=" + string(idVar(tl, depth)) + " vis=" + string(idArr(tl, value_inherit).Value(e_value_VISIBLE)) + " alpha=" + string(idArr(tl, value_inherit).Value(e_value_ALPHA)) + " mat=(" + string(idMat(tl, matrix_render).Real(IntType(12))) + "," + string(idMat(tl, matrix_render).Real(IntType(13))) + "," + string(idMat(tl, matrix_render).Real(IntType(14))) + ")");
					StringType nl73 = string_lower(idVar(tl, name));
					if (string_pos("eyelid", nl73) > IntType(0) || string_pos("pupil", nl73) > IntType(0) || tl == IntType(143559) || tl == IntType(143565))
					{
						file_text_write_string(df2, " SCA=(" + string(sqrt(idMat(tl, matrix_render).Real(IntType(0)) * idMat(tl, matrix_render).Real(IntType(0)) + idMat(tl, matrix_render).Real(IntType(1)) * idMat(tl, matrix_render).Real(IntType(1)) + idMat(tl, matrix_render).Real(IntType(2)) * idMat(tl, matrix_render).Real(IntType(2)))) + "," + string(sqrt(idMat(tl, matrix_render).Real(IntType(4)) * idMat(tl, matrix_render).Real(IntType(4)) + idMat(tl, matrix_render).Real(IntType(5)) * idMat(tl, matrix_render).Real(IntType(5)) + idMat(tl, matrix_render).Real(IntType(6)) * idMat(tl, matrix_render).Real(IntType(6)))) + "," + string(sqrt(idMat(tl, matrix_render).Real(IntType(8)) * idMat(tl, matrix_render).Real(IntType(8)) + idMat(tl, matrix_render).Real(IntType(9)) * idMat(tl, matrix_render).Real(IntType(9)) + idMat(tl, matrix_render).Real(IntType(10)) * idMat(tl, matrix_render).Real(IntType(10)))) + ")" + " localSCA=(" + string(idVar(tl, value).Value(e_value_SCA_X)) + "," + string(idVar(tl, value).Value(e_value_SCA_Y)) + "," + string(idVar(tl, value).Value(e_value_SCA_Z)) + ")");
					}
					file_text_writeln(df2);
					file_text_close(df2);
				}
			}
			if (global::_app->xr_gml_frame >= IntType(575) && global::_app->xr_gml_frame <= IntType(595))
			{
				StringType nl71 = string_lower(idVar(tl, name));
				if (string_pos("pupil", nl71) > IntType(0) || string_pos("eye", nl71) > IntType(0) || idVar(tl, type) == e_tl_type_ITEM)
				{
					RealType culled71 = IntType(0);
					StringType why71 = "-";
					if (!idArr(tl, value_inherit).Value(e_value_VISIBLE))
					{
						culled71 = IntType(1);
						why71 = "vis";
					}
					else
						if ((idArr(tl, value_inherit).Value(e_value_ALPHA) * IntType(1000)) == IntType(0))
						{
							culled71 = IntType(1);
							why71 = "alpha";
						}
						else
							if ((global::_app->exportmovie_high_quality > 0 && idVar(tl, hq_hiding) > 0) || (!(global::_app->exportmovie_high_quality > 0) && idVar(tl, lq_hiding) > 0))
							{
								culled71 = IntType(1);
								why71 = "hqlq";
							}
							else
								if (idVar(tl, hide) > 0 && !global::render_hidden)
								{
									culled71 = IntType(1);
									why71 = "hide";
								}
								else
									if (idVar(tl, glow) > 0 && idVar(tl, only_render_glow) > 0)
									{
										culled71 = IntType(1);
										why71 = "glow";
									}
							
						
					
					
					IntType df71 = file_text_open_append(prefix + "_pupilvis.txt");
					if (df71 > IntType(0))
					{
						file_text_write_string(df71, "f" + string(global::_app->xr_gml_frame) + " id=" + string(tl) + " name=" + string(idVar(tl, name)) + " type=" + string(idVar(tl, type)) + " hide=" + string(idVar(tl, hide)) + " rh=" + string(global::render_hidden) + " hq=" + string(idVar(tl, hq_hiding)) + " lq=" + string(idVar(tl, lq_hiding)) + " vis=" + string(idArr(tl, value_inherit).Value(e_value_VISIBLE)) + " alpha=" + string(idArr(tl, value_inherit).Value(e_value_ALPHA)) + " culled=" + string(culled71) + " why=" + why71 + " pos=(" + string(idMat(tl, matrix_render).Real(IntType(12))) + "," + string(idMat(tl, matrix_render).Real(IntType(13))) + "," + string(idMat(tl, matrix_render).Real(IntType(14))) + ")");
						file_text_writeln(df71);
						file_text_close(df71);
					}
				}
			}
			if (!idArr(tl, value_inherit).Value(e_value_VISIBLE))
				continue;
			if ((idArr(tl, value_inherit).Value(e_value_ALPHA) * IntType(1000)) == IntType(0))
				continue;
			if ((global::_app->exportmovie_high_quality > 0 && idVar(tl, hq_hiding) > 0) || (!(global::_app->exportmovie_high_quality > 0) && idVar(tl, lq_hiding) > 0))
				continue;
			if (idVar(tl, hide) > 0 && !global::render_hidden)
				continue;
			if (idVar(tl, glow) > 0 && idVar(tl, only_render_glow) > 0)
				continue;
			RealType glowF = IntType(0);
			if (idVar(tl, glow) > 0)
				glowF = IntType(1);
			RealType onlyGlowF = IntType(0);
			if (idVar(tl, only_render_glow) > 0)
				onlyGlowF = IntType(1);
			lib_xr_bridge_set_draw_state(clamp(idArr(tl, value_inherit).Value(e_value_ALPHA), IntType(0), IntType(1)), idArr(tl, value_inherit).Value(e_value_RGB_MUL), idArr(tl, value_inherit).Value(e_value_MIX_COLOR), idArr(tl, value_inherit).Value(e_value_MIX_PERCENT), idArr(tl, value_inherit).Value(e_value_EMISSIVE));
			lib_xr_bridge_set_draw_state_glow(glowF, onlyGlowF, idVar(tl, glow_texture), idArr(tl, value_inherit).Value(e_value_GLOW_COLOR));
			VarType t = idVar(tl, type);
			MatrixType m = idMat(tl, matrix_render);
			if (t != e_tl_type_BODYPART)
				lib_xr_bridge_set_tex_for(tl);
			switch ((IntType)t)
			{
				case e_tl_type_BODYPART:
				{
					if (ds_exists(idInt(tl, model_shape_vbuffer_map), ds_type_map))
					{
						IntType shapeCount = IntType(0);
						if (idVar(tl, model_part) != null_ && ds_exists(idInt(idVar(tl, model_part), shape_list), ds_type_list))
							shapeCount = ds_list_size(idInt(idVar(tl, model_part), shape_list));
						for (IntType si = IntType(0); si < shapeCount; si++)
						{
							VarType shape = DsList(idInt(idVar(tl, model_part), shape_list)).Value(si);
							VarType vb = DsMap(idInt(tl, model_shape_vbuffer_map)).Value(shape);
							if (vb != null_ && !vbuffer_is_empty(vb))
							{
								IntType sid = shape;
								VarType sm = xr_bridge_shape_matrix_at(tl, sid, si);
								MatrixType rm = matrix_multiply(sm, m);
								VarType stm = xr_bridge_shape_tl_matrix(sid);
								if (!is_undefined(stm))
									rm = matrix_multiply(sm, stm);
								ArrType sflags = xr_bridge_shape_flags_at(tl, sid, si);
								VarType _bcol = idArr(tl, value_inherit).Value(e_value_RGB_MUL);
								if (idVar(tl, temp) != null_ && idVar(idVar(tl, temp), model_use_blend_color) > 0)
									_bcol = color_multiply(_bcol, idVar(idVar(tl, temp), model_blend_color));
								RealType glowF = IntType(0);
								if (idVar(tl, glow) > 0)
									glowF = IntType(1);
								RealType onlyGlowF = IntType(0);
								if (idVar(tl, only_render_glow) > 0)
									onlyGlowF = IntType(1);
								lib_xr_bridge_set_draw_state(clamp(idArr(tl, value_inherit).Value(e_value_ALPHA) * sflags.Value(IntType(4)), IntType(0), IntType(1)), color_multiply(_bcol, sflags.Value(IntType(3))), idArr(tl, value_inherit).Value(e_value_MIX_COLOR), idArr(tl, value_inherit).Value(e_value_MIX_PERCENT), idArr(tl, value_inherit).Value(e_value_EMISSIVE));
								lib_xr_bridge_set_draw_state_glow(glowF, onlyGlowF, idVar(tl, glow_texture), idArr(tl, value_inherit).Value(e_value_GLOW_COLOR));
								if (global::_app->rs < IntType(3))
								{
									lib_xr_bridge_diag_m(IntType(0), tl, IntType(0), IntType(0), IntType(0), IntType(0), IntType(0), IntType(0), IntType(0), IntType(0));
									lib_xr_bridge_diag_m(IntType(1), global::_app->rs, m.Real(IntType(0)), m.Real(IntType(1)), m.Real(IntType(2)), m.Real(IntType(3)), m.Real(IntType(4)), m.Real(IntType(5)), m.Real(IntType(6)), m.Real(IntType(7)));
									lib_xr_bridge_diag_m(IntType(2), global::_app->rs, m.Real(IntType(8)), m.Real(IntType(9)), m.Real(IntType(10)), m.Real(IntType(11)), m.Real(IntType(12)), m.Real(IntType(13)), m.Real(IntType(14)), m.Real(IntType(15)));
									lib_xr_bridge_diag_m(IntType(3), global::_app->rs, sm.Value(IntType(0)), sm.Value(IntType(1)), sm.Value(IntType(2)), sm.Value(IntType(3)), sm.Value(IntType(4)), sm.Value(IntType(5)), sm.Value(IntType(6)), sm.Value(IntType(7)));
									lib_xr_bridge_diag_m(IntType(4), global::_app->rs, sm.Value(IntType(8)), sm.Value(IntType(9)), sm.Value(IntType(10)), sm.Value(IntType(11)), sm.Value(IntType(12)), sm.Value(IntType(13)), sm.Value(IntType(14)), sm.Value(IntType(15)));
									lib_xr_bridge_diag_m(IntType(5), global::_app->rs, rm.Real(IntType(0)), rm.Real(IntType(1)), rm.Real(IntType(2)), rm.Real(IntType(3)), rm.Real(IntType(4)), rm.Real(IntType(5)), rm.Real(IntType(6)), rm.Real(IntType(7)));
									lib_xr_bridge_diag_m(IntType(6), global::_app->rs, rm.Real(IntType(8)), rm.Real(IntType(9)), rm.Real(IntType(10)), rm.Real(IntType(11)), rm.Real(IntType(12)), rm.Real(IntType(13)), rm.Real(IntType(14)), rm.Real(IntType(15)));
									lib_xr_bridge_diag_m(IntType(7), global::_app->rs, sflags.Value(IntType(0)), sflags.Value(IntType(1)), sflags.Value(IntType(2)), sid, IntType(0), IntType(0), IntType(0), IntType(0));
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
								lib_xr_bridge_set_matrix(rm.Real(IntType(0)), rm.Real(IntType(1)), rm.Real(IntType(2)), rm.Real(IntType(3)), rm.Real(IntType(4)), rm.Real(IntType(5)), rm.Real(IntType(6)), rm.Real(IntType(7)), rm.Real(IntType(8)), rm.Real(IntType(9)), rm.Real(IntType(10)), rm.Real(IntType(11)), rm.Real(IntType(12)), rm.Real(IntType(13)), rm.Real(IntType(14)), rm.Real(IntType(15)));
								lib_xr_bridge_set_tex_for(sid);
								lib_xr_bridge_draw_vbuffer(vb, -IntType(1), IntType(0));
							}
						}
					}
					break;
				}
				
				case e_tl_type_BLOCK:
				{
					if (idVar(tl, temp) == null_)
						break;
					VarType res = idVar(tl, render_res_diffuse);
					VarType tintGrass = (res != null_ ? idVar(res, color_grass) : -1.0);
					VarType tintFoliage = (res != null_ ? idVar(res, color_foliage) : -1.0);
					VarType tintWater = (res != null_ ? idVar(res, color_water) : -1.0);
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
					if (idVar(tl, temp) == null_ || idVar(idVar(tl, temp), scenery) == null_)
						break;
					lib_xr_bridge_set_matrix(m.Real(IntType(0)), m.Real(IntType(1)), m.Real(IntType(2)), m.Real(IntType(3)), m.Real(IntType(4)), m.Real(IntType(5)), m.Real(IntType(6)), m.Real(IntType(7)), m.Real(IntType(8)), m.Real(IntType(9)), m.Real(IntType(10)), m.Real(IntType(11)), m.Real(IntType(12)), m.Real(IntType(13)), m.Real(IntType(14)), m.Real(IntType(15)));
					for (IntType d = IntType(0); d < IntType(3); d++)
					{
						for (IntType c = IntType(0); c < IntType(12); c++)
						{
							VarType vb = idVar(idVar(idVar(tl, temp), scenery), block_vbuffer)[d][c];
							if (vb == null_)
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
					if (global::_app->xr_gml_frame >= IntType(598) && global::_app->xr_gml_frame <= IntType(602))
					{
						IntType df = file_text_open_append(prefix + "_itemdiag.txt");
						if (df > IntType(0))
						{
							file_text_write_string(df, "f" + string(global::_app->xr_gml_frame) + " id=" + string(tl) + " name=" + string(idVar(tl, name)) + " ivb=" + string(idVar(tl, item_vbuffer) != null_) + " temp=" + string(idVar(tl, temp) != null_) + " tvb=" + string(idVar(tl, temp) != null_ && idVar(idVar(tl, temp), item_vbuffer) != null_) + " vis=" + string(idArr(tl, value_inherit).Value(e_value_VISIBLE)) + " alpha=" + string(idArr(tl, value_inherit).Value(e_value_ALPHA)) + " mat=(" + string(m.Real(IntType(12))) + "," + string(m.Real(IntType(13))) + "," + string(m.Real(IntType(14))) + ")");
							file_text_writeln(df);
							file_text_close(df);
						}
					}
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
					if (idVar(tl, temp) != null_ && !is_undefined(idVar(idVar(tl, temp), shape_vbuffer)))
					{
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
		VarType ms = lib_xr_bridge_end_frame();
		global::_app->xr_bridge_did_render = (ms > IntType(0));
		return global::_app->xr_bridge_did_render;
	}

	VarType xr_bridge_shape_matrix_arr(IntType tl, VarType shapeId)
	{
		ArrType ident = ArrType::From({ IntType(1), IntType(0), IntType(0), IntType(0), IntType(0), IntType(1), IntType(0), IntType(0), IntType(0), IntType(0), IntType(1), IntType(0), IntType(0), IntType(0), IntType(0), IntType(1) });
		if (idVar(tl, model_part) == null_)
			return ident;
		if (ds_exists(idInt(idVar(tl, model_part), shape_list), ds_type_list))
		{
			for (IntType s = IntType(0); s < ds_list_size(idInt(idVar(tl, model_part), shape_list)); s++)
			{
				VarType shape = DsList(idInt(idVar(tl, model_part), shape_list)).Value(s);
				if (shape == shapeId && !is_undefined(ObjType(obj_model_shape, shape)->matrix))
					return ObjType(obj_model_shape, shape)->matrix;
			}
		}
		return ident;
	}

	ArrType xr_bridge_shape_flags(IntType tl, VarType shapeId)
	{
		ArrType res = ArrType::From({ IntType(0), IntType(0), IntType(0), c_white, IntType(1) });
		if (idVar(tl, model_part) == null_)
			return res;
		if (ds_exists(idInt(idVar(tl, model_part), shape_list), ds_type_list))
		{
			for (IntType s = IntType(0); s < ds_list_size(idInt(idVar(tl, model_part), shape_list)); s++)
			{
				VarType shape = DsList(idInt(idVar(tl, model_part), shape_list)).Value(s);
				if (shape == shapeId)
				{
					res[IntType(0)] = IntType(1);
					res[IntType(1)] = ObjType(obj_model_shape, shape)->item_bounce;
					res[IntType(2)] = ObjType(obj_model_shape, shape)->face_camera;
					res[IntType(3)] = ObjType(obj_model_shape, shape)->color_blend;
					res[IntType(4)] = ObjType(obj_model_shape, shape)->color_alpha;
					return res;
				}
			}
		}
		return res;
	}

	VarType xr_bridge_shape_matrix_at(VarType tl, IntType sid, IntType si)
	{
		ArrType ident = ArrType::From({ IntType(1), IntType(0), IntType(0), IntType(0), IntType(0), IntType(1), IntType(0), IntType(0), IntType(0), IntType(0), IntType(1), IntType(0), IntType(0), IntType(0), IntType(0), IntType(1) });
		if (idVar(tl, model_part) == null_)
			return ident;
		if (!ds_exists(idInt(idVar(tl, model_part), shape_list), ds_type_list))
			return ident;
		if (si >= IntType(0) && si < ds_list_size(idInt(idVar(tl, model_part), shape_list)))
		{
			VarType shape = DsList(idInt(idVar(tl, model_part), shape_list)).Value(si);
			if (shape == sid && !is_undefined(ObjType(obj_model_shape, shape)->matrix))
				return ObjType(obj_model_shape, shape)->matrix;
		}
		return ident;
	}

	VarType xr_bridge_shape_tl_matrix(IntType sid)
	{
		IntType n = ds_list_size(global::render_list);
		StringType sidStr = string(sid);
		for (IntType i = IntType(0); i < n; i++)
		{
			VarType t = DsList(global::render_list).Value(i);
			if (string(t) == sidStr && string_pos("Eyelid", idVar(t, name)) > IntType(0))
				return idMat(t, matrix_render);
		}
		return VarType();
	}

void xr_frame_toplevel_register()
	{
		for (IntType ri = IntType(0); ri < ds_list_size(global::render_list); ri++)
		{
			VarType rtl = DsList(global::render_list).Value(ri);
			if (rtl == global::_app->timeline_camera)
				continue;
			VarType rt = idVar(rtl, type);
			if (rt == e_tl_type_BODYPART)
			{
				if (idVar(rtl, model_part) != null_ && ds_exists(idInt(idVar(rtl, model_part), shape_list), ds_type_list) && idVar(rtl, model_part_shape_tex) != null_ && !is_undefined(idVar(rtl, model_part_shape_tex)))
				{
					for (IntType rs = IntType(0); rs < ds_list_size(idInt(idVar(rtl, model_part), shape_list)); rs++)
					{
						VarType rspr = idVar(rtl, model_part_shape_tex).Value(rs);
						if (rspr > IntType(0) && sprite_exists((IntType)(rspr)))
							lib_xr_bridge_reg_shape(DsList(idInt(idVar(rtl, model_part), shape_list)).Value(rs), rspr);
						IntType dshid = DsList(idInt(idVar(rtl, model_part), shape_list)).Value(rs);
						VarType dvb = -IntType(1);
						RealType dst = IntType(0);
						if (ds_exists(idInt(rtl, model_shape_vbuffer_map), ds_type_map))
						{
							VarType dmv = DsMap(idInt(rtl, model_shape_vbuffer_map)).Value(string(dshid));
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
						lib_xr_bridge_diag_shape(rtl, rs, dvb, dst);
					}
				}
			}
			else
				if (rt == e_tl_type_BLOCK || rt == e_tl_type_SCENERY)
				{
					VarType bres = idVar(rtl, render_res_diffuse);
					if (bres == null_ || !res_is_ready(bres))
						bres = global::mc_res;
					IntType bspr = idInt(bres, block_sheet_texture);
					if (bspr > IntType(0) && sprite_exists(bspr))
						lib_xr_bridge_reg_shape(rtl, bspr);
				}
				else
					if (rt == e_tl_type_ITEM)
					{
						VarType ires = idVar(rtl, item_res);
						if (ires == null_ || !res_is_ready(ires))
							ires = global::mc_res;
						if (ObjType(obj_resource, ires)->item_sheet_texture != null_)
						{
							VarType slot = idVar(rtl, value).Value(e_value_ITEM_SLOT);
							if (slot <= IntType(0))
								slot = idArr(rtl, value_inherit).Value(e_value_ITEM_SLOT);
							if (slot < IntType(0))
								slot = IntType(0);
							RealType gwid = IntType(16);
							RealType ghei = IntType(16);
							if (!is_undefined(ObjType(obj_resource, ires)->item_sheet_size))
							{
								if (array_length(VarType::CreateRef(ObjType(obj_resource, ires)->item_sheet_size)) >= IntType(2))
								{
									gwid = ObjType(obj_resource, ires)->item_sheet_size.Value(IntType(0));
									ghei = ObjType(obj_resource, ires)->item_sheet_size.Value(IntType(1));
								}
							}
							RealType col = mod(slot, gwid);
							RealType row = (IntType)(slot / gwid);
							RealType cw = 1.0 / gwid;
							RealType ch = 1.0 / ghei;
							IntType ispr = ObjType(obj_resource, ires)->item_sheet_texture;
							if (ispr > IntType(0) && sprite_exists(ispr))
								lib_xr_bridge_reg_shape(rtl, ispr);
						}
						else
						{
							VarType ispr = ObjType(obj_resource, ires)->texture;
							if (ispr > IntType(0) && sprite_exists((IntType)(ispr)))
								lib_xr_bridge_reg_shape_force(rtl, ispr);
						}
						
					}
					else
						if (rt == e_tl_type_TEXT)
						{
							for (IntType ti = IntType(0); ti < IntType(2); ti++)
							{
								IntType tspr = idVar(rtl, text_texture).Value(ti);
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
									IntType mspr = idInt(mres, block_sheet_texture);
									if (mspr > IntType(0) && sprite_exists(mspr))
										lib_xr_bridge_reg_shape(rtl, mspr);
									if (idInt(idVar(idVar(rtl, temp), model), model_block_map) != null_ && ds_exists(idInt(idVar(idVar(rtl, temp), model), model_block_map), ds_type_map))
									{
										IntType mi = IntType(0);
										VarType mk = ds_map_find_first(idInt(idVar(idVar(rtl, temp), model), model_block_map));
										while (!is_undefined(mk) && mi < IntType(12))
										{
											VarType mtex = -IntType(1);
											withOne (Object, mres, global::_app->id)
												mtex = res_get_model_texture(self, mk);
											
											if (mtex > IntType(0) && sprite_exists((IntType)(mtex)))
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
									if (ptex > IntType(0) && sprite_exists((IntType)(ptex)))
										lib_xr_bridge_reg_shape(rtl, ptex);
								}
								else
								{
									if (idVar(rtl, temp) != null_)
									{
										VarType stexobj = idArr(rtl, value_inherit).Value(e_value_TEXTURE_OBJ);
										VarType stex = -IntType(1);
										withOne (Object, idVar(rtl, temp), global::_app->id)
											stex = temp_get_shape_tex(temp_get_shape_texobj(self, stexobj));
										
										if (stex > IntType(0) && sprite_exists((IntType)(stex)))
											lib_xr_bridge_reg_shape(rtl, stex);
									}
								}
							
						
					
				
			
			
		}
	}

ArrType xr_frame_toplevel_flags_default()
	{
		ArrType res = ArrType::From({ IntType(0), IntType(0), IntType(0), c_white, IntType(1) });
		if (idVar(tl, model_part) == null_)
			return res;
		if (!ds_exists(idInt(idVar(tl, model_part), shape_list), ds_type_list))
			return res;
		if (si >= IntType(0) && si < ds_list_size(idInt(idVar(tl, model_part), shape_list)))
		{
			VarType shape = DsList(idInt(idVar(tl, model_part), shape_list)).Value(si);
			if (shape == sid)
			{
				res[IntType(0)] = IntType(1);
				res[IntType(1)] = ObjType(obj_model_shape, shape)->item_bounce;
				res[IntType(2)] = ObjType(obj_model_shape, shape)->face_camera;
				res[IntType(3)] = ObjType(obj_model_shape, shape)->color_blend;
				res[IntType(4)] = ObjType(obj_model_shape, shape)->color_alpha;
			}
		}
		return res;
	}
}
