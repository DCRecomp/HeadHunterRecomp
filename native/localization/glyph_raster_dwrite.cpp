// SPDX-License-Identifier: MIT
#include "localization/glyph_raster.h"

#include "core/com_scope.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <map>

namespace hh::native::localization {
namespace {

using Microsoft::WRL::ComPtr;

class DWriteRaster final : public IGlyphRaster {
public:
    bool init() {
        return SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                             reinterpret_cast<IUnknown**>(dw_.GetAddressOf()))) &&
               SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.GetAddressOf())) &&
               SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic_))) &&
               SUCCEEDED(dw_->GetSystemFontCollection(&fonts_));
    }

    std::vector<float> advances(const GlyphStyle& s, std::span<const char32_t> chars) override {
        std::vector<float> r(chars.size(), -1.f);
        for (size_t i = 0; i < chars.size(); ++i) {
            const Glyph g = glyph(s, chars[i]);
            if (!g.face) continue;
            DWRITE_GLYPH_METRICS m{};
            DWRITE_FONT_METRICS  f{};
            g.face->GetMetrics(&f);
            if (SUCCEEDED(g.face->GetDesignGlyphMetrics(&g.index, 1, &m)) && f.designUnitsPerEm)
                r[i] = float(m.advanceWidth) / float(f.designUnitsPerEm);
        }
        return r;
    }

    float cap_height(const GlyphStyle& s) override {
        for (const std::string& n : s.families)
            if (IDWriteFontFace* f = face(n, s.weight)) {
                DWRITE_FONT_METRICS m{};
                f->GetMetrics(&m);
                if (m.designUnitsPerEm && m.capHeight) return float(m.capHeight) / float(m.designUnitsPerEm);
            }
        return 0.7f;
    }

    bool draw(const GlyphStyle& s, float em, float stretch, std::span<const GlyphCell> cells, uint32_t w, uint32_t h,
              std::vector<uint8_t>& out) override {
        ComPtr<IWICBitmap>           bmp;
        ComPtr<ID2D1RenderTarget>    rt;
        ComPtr<ID2D1SolidColorBrush> white;
        const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                                        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (FAILED(wic_->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp)) ||
            FAILED(d2d_->CreateWicBitmapRenderTarget(bmp.Get(), props, &rt)) ||
            FAILED(rt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &white)))
            return false;
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        rt->BeginDraw();
        rt->Clear(D2D1::ColorF(0, 0, 0, 0));
        rt->SetTransform(D2D1::Matrix3x2F::Scale(stretch, 1.f));
        for (const GlyphCell& c : cells) {
            const Glyph g = glyph(s, c.ch);
            if (!g.face) continue;
            DWRITE_GLYPH_RUN run{};
            run.fontFace = g.face, run.fontEmSize = em, run.glyphCount = 1, run.glyphIndices = &g.index;
            // sem o corte, um sinal mais alto que a linha entrava na celula da prateleira vizinha
            rt->PushAxisAlignedClip(D2D1::RectF(c.left / stretch, c.top, c.right / stretch, c.bottom), D2D1_ANTIALIAS_MODE_ALIASED);
            rt->DrawGlyphRun(D2D1::Point2F(c.x / stretch, c.baseline), &run, white.Get(), DWRITE_MEASURING_MODE_NATURAL);
            rt->PopAxisAlignedClip();
        }
        if (FAILED(rt->EndDraw())) return false;
        std::vector<uint32_t> px(size_t(w) * h);
        WICRect               r{0, 0, INT(w), INT(h)};
        if (FAILED(bmp->CopyPixels(&r, w * 4, UINT(px.size() * 4), reinterpret_cast<BYTE*>(px.data())))) return false;
        out.resize(px.size());
        for (size_t i = 0; i < px.size(); ++i) out[i] = uint8_t(px[i] >> 24);
        return true;
    }

private:
    struct Glyph {
        IDWriteFontFace* face  = nullptr;
        UINT16           index = 0;
    };
    IDWriteFontFace* face(const std::string& family, int weight) {
        const auto [it, fresh] = faces_.try_emplace({family, weight});
        if (!fresh) return it->second.Get();
        UINT32                  i      = 0;
        BOOL                    exists = FALSE;
        ComPtr<IDWriteFontFamily> fam;
        ComPtr<IDWriteFont>       font;
        const std::wstring      name(family.begin(), family.end());  // ASCII
        if (SUCCEEDED(fonts_->FindFamilyName(name.c_str(), &i, &exists)) && exists && SUCCEEDED(fonts_->GetFontFamily(i, &fam)) &&
            SUCCEEDED(fam->GetFirstMatchingFont(DWRITE_FONT_WEIGHT(weight), DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &font)))
            font->CreateFontFace(&it->second);
        return it->second.Get();
    }
    Glyph glyph(const GlyphStyle& s, char32_t ch) {
        const UINT32 cp = UINT32(ch);
        for (const std::string& n : s.families)
            if (IDWriteFontFace* f = face(n, s.weight)) {
                UINT16 i = 0;
                if (SUCCEEDED(f->GetGlyphIndices(&cp, 1, &i)) && i) return {f, i};
            }
        return {};
    }

    ComScope                      com_;
    ComPtr<IDWriteFactory>        dw_;
    ComPtr<ID2D1Factory>          d2d_;
    ComPtr<IWICImagingFactory>    wic_;
    ComPtr<IDWriteFontCollection> fonts_;
    std::map<std::pair<std::string, int>, ComPtr<IDWriteFontFace>> faces_;
};

} // namespace

std::unique_ptr<IGlyphRaster> make_glyph_raster() {
    auto r = std::make_unique<DWriteRaster>();
    return r->init() ? std::move(r) : nullptr;
}

} // namespace hh::native::localization
