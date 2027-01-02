// SPDX-License-Identifier: GPL-3.0-or-later
// Use an explicitly chosen GPU at native resolution on the inactive desktop.
// No swap chain, window occlusion, cross-adapter presentation or vsync.
#include "d2d_adapter.h"
#include <d3d11.h>
#include <wrl/client.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

extern void __cdecl DebugString(const char *, ...);

namespace TestAdapter {
namespace {
	using Microsoft::WRL::ComPtr;
	struct Device {
		ComPtr<ID3D11DeviceContext> context;
		ComPtr<ID3D11Texture2D> image, staging;
		ComPtr<ID2D1RenderTarget> canvas;
		ComPtr<ID3D11Query> done[3];
		unsigned sent = 0;
	} gpu;

	HRESULT Readback(const Pixel32 *pixels, int stride)
	{
		const auto size = gpu.canvas->GetPixelSize();
		gpu.context->CopyResource(gpu.staging.Get(), gpu.image.Get());
		D3D11_MAPPED_SUBRESOURCE data{};
		HRESULT hr = gpu.context->Map(gpu.staging.Get(), 0, D3D11_MAP_READ, 0, &data);
		if (FAILED(hr)) return hr;
		for (UINT y = 0; y < size.height && !failed; ++y) {
			const auto *src = reinterpret_cast<const Pixel32 *>(static_cast<const BYTE *>(data.pData) + y * data.RowPitch);
			const auto *ref = reinterpret_cast<const Pixel32 *>(reinterpret_cast<const BYTE *>(pixels) + y * stride);
			for (UINT x = 0; x < size.width; ++x) {
				if ((src[x] ^ ref[x]) & 0xffffff) {
					DebugString("TEST stale GPU pixels at %u,%u expected=%06x actual=%06x\n",
						x, y, ref[x] & 0xffffff, src[x] & 0xffffff);
					failed = true;
					break;
				}
			}
		}
		gpu.context->Unmap(gpu.staging.Get(), 0);
		++checked;
		return S_OK;
	}
}

ID2D1RenderTarget *Target() { return gpu.canvas.Get(); }
void Reset() { gpu = {}; }

HRESULT Create(ID2D1Factory *factory, D2D1_SIZE_U size, D2D1_PIXEL_FORMAT format)
{
	ComPtr<IDXGIFactory1> dxgi;
	ComPtr<IDXGIAdapter1> adapter;
	ComPtr<ID3D11Device> device;
	DXGI_ADAPTER_DESC1 info{};
	HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&dxgi));
	if (SUCCEEDED(hr)) hr = dxgi->EnumAdapters1(index, &adapter);
	if (SUCCEEDED(hr)) hr = adapter->GetDesc1(&info);
	if (FAILED(hr)) return hr;
	if (info.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) return DXGI_ERROR_UNSUPPORTED;
	hr = D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
		nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &gpu.context);
	if (FAILED(hr)) return hr;

	D3D11_TEXTURE2D_DESC desc{};
	desc.Width = size.width;
	desc.Height = size.height;
	desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
	desc.Format = format.format;
	desc.BindFlags = D3D11_BIND_RENDER_TARGET;
	hr = device->CreateTexture2D(&desc, nullptr, &gpu.image);
	ComPtr<IDXGISurface> surface;
	if (SUCCEEDED(hr)) hr = gpu.image.As(&surface);
	const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_HARDWARE, format, 96, 96);
	if (SUCCEEDED(hr)) hr = factory->CreateDxgiSurfaceRenderTarget(surface.Get(), props, &gpu.canvas);
	if (FAILED(hr)) return hr;

	if (verify) {
		desc.Usage = D3D11_USAGE_STAGING;
		desc.BindFlags = 0;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		hr = device->CreateTexture2D(&desc, nullptr, &gpu.staging);
		if (FAILED(hr)) return hr;
	}
	for (auto &slot : gpu.done) {
		const D3D11_QUERY_DESC query{D3D11_QUERY_EVENT, 0};
		hr = device->CreateQuery(&query, &slot);
		if (FAILED(hr)) return hr;
	}
	char name[512] = {};
	WideCharToMultiByte(CP_UTF8, 0, info.Description, -1, name, sizeof(name), nullptr, nullptr);
	DebugString("TEST offscreen GPU %d: %s (%04x:%04x) %ux%u\n",
		index, name, info.VendorId, info.DeviceId, size.width, size.height);
	return S_OK;
}

HRESULT Submit(const Pixel32 *pixels, int stride)
{
	if (verify) return Readback(pixels, stride);

	// EndDraw alone need not wait for GPU execution. Keep the submission
	// queue bounded without forcing a readback during throughput tests.
	gpu.context->End(gpu.done[gpu.sent % 3].Get());
	gpu.context->Flush();
	if (++gpu.sent < 3) return S_OK;
	const DWORD begin = GetTickCount();
	for (;;) {
		const HRESULT hr = gpu.context->GetData(gpu.done[gpu.sent % 3].Get(), nullptr, 0, D3D11_ASYNC_GETDATA_DONOTFLUSH);
		if (hr != S_FALSE) return hr;
		if (GetTickCount() - begin >= 5000) return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
		SwitchToThread();
	}
}
}
