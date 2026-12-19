// ItemAlpha.cpp - S78o: the item mesh builder's alpha source.
//
// render_generate_item (is3d) extrudes the item's 3D mesh from
// surface_get_alpha_array(surf) - the alpha of the surface that
// draw_texture_part painted the design cell into. In the XR integration
// that surface readback comes back BLANK (the same blank-mirror family
// as the S56w texture issue), so the pixel-extrude produced nothing and
// the item mesh collapsed to the two flat faces (the full design rect) -
// the pupil stretched into the long vertical streak under its
// SCA_Y=32.42 keyframe.
//
// Fix: compute the alpha array straight from the resource's PNG file
// (the same file reg_png reads - its alpha is real) and cache it per
// resource. The array layout matches surface_get_alpha_array exactly:
// arr[px][py] = alpha 0..1, px = the column within the cell, py = the row.
#include "Generated/Scripts.hpp"
#include "Asset/Sprite.hpp"
#include <QImage>
#include <map>

namespace CppProject
{
	static std::map<double, ArrType> s_itemAlphaCache;

	ArrType item_alpha_cache(VarType res, RealType cellX, RealType cellY, RealType cellW, RealType cellH)
	{
		const double key = (double)(RealType)res;
		auto it = s_itemAlphaCache.find(key);
		if (it != s_itemAlphaCache.end())
			return it->second;

		ArrType arr;
		StringType fn = global::_app->project_folder + "/" + string(idVar(res, filename));
		QImage img((QString)fn);
		// S132: mc_res items have no per-item PNG on disk (the sheet is
		// assembled at runtime from the pack textures, filename points at
		// the .midata pack) - the QImage above comes back null and the
		// extrude produced NO pixel vertices (the sword/pupils collapsed
		// to the two flat faces = the "2D instead of 3D" defect). Crop the
		// alpha from the resource's item_sheet_texture sprite instead - the
		// loader's Sprite mirror holds the real assembled sheet with alpha
		// (texUpload: 26% opaque for the 512x512 mc item sheet).
		if (img.isNull())
		{
			IntType sheet = idInt(res, item_sheet_texture);
			if (sheet > IntType(0))
			{
				if (Sprite* spr = FindSprite(sheet))
				{
					if (!spr->frames.isEmpty())
						img = spr->frames[0]->image;
				}
			}
		}
		if (!img.isNull())
		{
			if (img.format() != QImage::Format_RGBA8888)
				img = img.convertToFormat(QImage::Format_RGBA8888);
			const int cw = (int)ceil(cellW);
			const int ch = (int)ceil(cellH);
			const int sx = (int)floor(cellX);
			const int sy = (int)floor(cellY);
			for (int px = 0; px < cw; px++)
			{
				ArrType col;
				for (int py = 0; py < ch; py++)
				{
					const int sx2 = sx + px;
					const int sy2 = sy + py;
					RealType a = 0.0;
					if (sx2 >= 0 && sx2 < img.width() && sy2 >= 0 && sy2 < img.height())
					{
						const QRgb px2 = img.pixel(sx2, sy2);
						a = (RealType)qAlpha(px2) / 255.0;
					}
					col[py] = a;
				}
				arr[px] = col;
			}
		}
		s_itemAlphaCache[key] = arr;
		return arr;
	}
}
