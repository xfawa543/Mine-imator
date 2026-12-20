#include "Texture.hpp"

#include "GraphicsApiHandler.hpp"

namespace CppProject
{
	QHash<IntType, BoolType> Texture::hasMipMaps;

#if API_D3D11
	QHash<IntType, ID3D11ShaderResourceView*> Texture::d3dIdSRVMap;
	IntType Texture::d3dSRVNextId = 1;

	Texture::Texture(const QImage& img)
	{
		if (!img.width() || !img.height())
			return;

		// Create texture
		const uchar* imgBits = img.constBits();
		D3D11_TEXTURE2D_DESC texDesc = {};
		texDesc.Width = img.width();
		texDesc.Height = img.height();
		texDesc.MipLevels = 0;
		texDesc.ArraySize = 1;
		texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		texDesc.SampleDesc.Count = 1;
		texDesc.Usage = D3D11_USAGE_DEFAULT;
		texDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
		texDesc.CPUAccessFlags = 0;
		texDesc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;

		// DirectX 10 max width/height
		QImage imgScaled;
		IntType maxSize = GFX->GetMaxSize();
		if (img.width() > maxSize || img.height() > maxSize)
		{
			if (img.width() > maxSize) 
				imgScaled = img.scaledToWidth(maxSize);
			else
				imgScaled = img.scaledToHeight(maxSize);

			texDesc.Width = imgScaled.width();
			texDesc.Height = imgScaled.height();
			imgBits = imgScaled.constBits();
		}

		D3DCheckError(D3DDevice->CreateTexture2D(&texDesc, nullptr, &d3dTex));

		// Create SRV
		D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
		srvDesc.Format = texDesc.Format;
		srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
		srvDesc.Texture2D.MipLevels = -1;
		D3DCheckError(D3DDevice->CreateShaderResourceView(d3dTex, &srvDesc, &d3dSRV));
		d3dIdSRVMap[d3dSRVNextId] = d3dSRV;
		d3dSRVId = d3dSRVNextId++;

		// Upload data from QImage
		D3DContext->UpdateSubresource(d3dTex, 0, nullptr, imgBits, texDesc.Width * 4, texDesc.Width * texDesc.Height * 4);
	}

	Texture::~Texture()
	{
		if (d3dSRVId)
		{
			d3dIdSRVMap.remove(d3dSRVId);
			releaseAndReset(d3dTex);
			releaseAndReset(d3dSRV);

			hasMipMaps.remove(d3dSRVId);
		}
	}

	IntType Texture::GetId()
	{
		// Generate mipmaps if needed
		if (d3dSRVId && GFX->mipMap && !hasMipMaps.contains(d3dSRVId))
		{
			D3DContext->GenerateMips(d3dSRV);
			hasMipMaps[d3dSRVId] = true;
		}
		return d3dSRVId;
	}

	// S136diag: staging readback of the GPU texture (same pattern as
	// FrameBuffer::CopyData). Returns the live GPU content as RGBA8888.
	QImage Texture::CopyToImage()
	{
		if (!d3dTex || !d3dSRVId)
			return QImage();

		D3D11_TEXTURE2D_DESC texDesc = {};
		d3dTex->GetDesc(&texDesc);

		// Mip 0 only: create a 1-mip staging texture and copy JUST mip 0.
		// CopyResource would require identical mip chains (the live texture
		// has the full GENERATE_MIPS chain) and silently fail - the first
		// probe returned a fully transparent readback for that reason.
		D3D11_TEXTURE2D_DESC stageDesc = texDesc;
		stageDesc.MipLevels = 1;
		stageDesc.Usage = D3D11_USAGE_STAGING;
		stageDesc.BindFlags = 0;
		stageDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		stageDesc.MiscFlags = 0;
		ID3D11Texture2D* stagingTex = nullptr;
		D3DCheckError(D3DDevice->CreateTexture2D(&stageDesc, nullptr, &stagingTex));
		if (!stagingTex)
			return QImage();

		D3D11_BOX box = {};
		box.right = texDesc.Width;
		box.bottom = texDesc.Height;
		box.back = 1; // 2D copy: back MUST be >= 1, or the copy silently no-ops
		D3DContext->CopySubresourceRegion(stagingTex, 0, 0, 0, 0, d3dTex, 0, &box);
		D3D11_MAPPED_SUBRESOURCE mapped = {};
		D3DCheckError(D3DContext->Map(stagingTex, 0, D3D11_MAP_READ, 0, &mapped));

		QImage img(texDesc.Width, texDesc.Height, QImage::Format_RGBA8888);
		const int rowBytes = texDesc.Width * 4;
		for (int y = 0; y < (int)texDesc.Height; y++)
			memcpy(img.bits() + y * rowBytes, (const uchar*)mapped.pData + y * mapped.RowPitch, rowBytes);

		D3DContext->Unmap(stagingTex, 0);
		stagingTex->Release();
		return img;
	}
#else
	Texture::Texture(const QImage& img)
	{
		// Flip incoming data vertically
		IntType rowSize = img.width() * 4;
		GLubyte* data = new GLubyte[rowSize * img.height()];
		for (IntType y = 0; y < img.height(); y++)
			memcpy( data + rowSize * y, img.scanLine(img.height() - 1 - y), rowSize);

		GFX->glGenTextures(1, &glTexId);
		GFX->glBindTexture(GL_TEXTURE_2D, glTexId);
		GFX->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, img.width(), img.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
		GFX->glBindTexture(GL_TEXTURE_2D, 0);
		GL_CHECK_ERROR();

		delete[] data;
	}

	Texture::~Texture()
	{
		GFX->glDeleteTextures(1, &glTexId);
		GL_CHECK_ERROR();

		hasMipMaps.remove(glTexId);
	}

	IntType Texture::GetId()
	{
		// Generate mipmaps if needed
		if (GFX->mipMap && !hasMipMaps.contains(glTexId))
		{
			GFX->glBindTexture(GL_TEXTURE_2D, glTexId);
			GFX->glGenerateMipmap(GL_TEXTURE_2D);
			GFX->glBindTexture(GL_TEXTURE_2D, 0);
			GL_CHECK_ERROR();

			hasMipMaps[glTexId] = true;
		}

		return glTexId;
	}

	QImage Texture::CopyToImage()
	{
		// S136diag: GL branch - not needed for the D3D11 build; the size
		// would have to be tracked separately for glGetTexImage.
		return QImage();
	}
#endif
}