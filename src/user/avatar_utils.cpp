#include "user.h"
#include "window_text.h"

#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <array>
#include <filesystem>

namespace {
class GdiplusSessionZjx {
public:
    GdiplusSessionZjx() {
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&token_, &input, nullptr);
    }
    ~GdiplusSessionZjx() { Gdiplus::GdiplusShutdown(token_); }

private:
    ULONG_PTR token_ = 0;
};

GdiplusSessionZjx session;

using app_internal::wide;

int defaultIndex(const std::string& path) {
    if (path.rfind("default:", 0) != 0) return 0;
    try { return std::clamp(std::stoi(path.substr(8)) - 1, 0, 5); }
    catch (...) { return 0; }
}
}

std::vector<std::string> AvatarUtilsZjx::defaultAvatars() {
    return {"default:1", "default:2", "default:3", "default:4", "default:5", "default:6"};
}

// 让图片变圆
HBITMAP AvatarUtilsZjx::circularBitmap(const std::string& avatarPath,
                                       const std::wstring& fallbackText,
                                       int diameter, unsigned int frameIndex) {
    if (diameter <= 0) return nullptr;
    (void)fallbackText;
    Gdiplus::Bitmap target(diameter, diameter, PixelFormat32bppRGB);
    Gdiplus::Graphics graphics(&target);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    graphics.Clear(Gdiplus::Color(255, 255, 255, 255));
    Gdiplus::GraphicsPath clipPath;
    clipPath.AddEllipse(1, 1, diameter - 2, diameter - 2);
    graphics.SetClip(&clipPath);

    bool drawn = false;
    if (avatarPath.rfind("default:", 0) != 0 && !avatarPath.empty()) {
        Gdiplus::Image image(wide(avatarPath).c_str());
        if (image.GetLastStatus() == Gdiplus::Ok && image.GetWidth() && image.GetHeight()) {
            UINT dimensionCount = image.GetFrameDimensionsCount();
            if (dimensionCount > 0) {
                std::vector<GUID> dimensions(dimensionCount);
                if (image.GetFrameDimensionsList(dimensions.data(), dimensionCount) == Gdiplus::Ok) {
                    const UINT count = image.GetFrameCount(&dimensions.front());
                    if (count > 1) image.SelectActiveFrame(&dimensions.front(), frameIndex % count);
                }
            }
            const double sourceRatio = static_cast<double>(image.GetWidth()) / image.GetHeight();
            UINT sourceX = 0;
            UINT sourceY = 0;
            UINT sourceWidth = image.GetWidth();
            UINT sourceHeight = image.GetHeight();
            if (sourceRatio > 1.0) {
                sourceWidth = sourceHeight;
                sourceX = (image.GetWidth() - sourceWidth) / 2;
            } else {
                sourceHeight = sourceWidth;
                sourceY = (image.GetHeight() - sourceHeight) / 2;
            }
            graphics.DrawImage(&image, Gdiplus::Rect(0, 0, diameter, diameter),
                               sourceX, sourceY, sourceWidth, sourceHeight,
                               Gdiplus::UnitPixel);
            drawn = true;
        }
    }
    if (!drawn) {
        static const std::array<Gdiplus::Color, 6> colors{
            Gdiplus::Color(255, 42, 109, 117), Gdiplus::Color(255, 58, 99, 155),
            Gdiplus::Color(255, 167, 83, 59), Gdiplus::Color(255, 92, 116, 67),
            Gdiplus::Color(255, 122, 86, 145), Gdiplus::Color(255, 176, 122, 45)};
        const int index = defaultIndex(avatarPath);
        Gdiplus::SolidBrush background(colors[index]);
        graphics.FillEllipse(&background, 0, 0, diameter, diameter);
        Gdiplus::SolidBrush light(Gdiplus::Color(238, 255, 255, 255));
        Gdiplus::SolidBrush dark(Gdiplus::Color(210, 31, 39, 46));
        Gdiplus::Pen lightPen(Gdiplus::Color(238, 255, 255, 255),
                              std::max(2.0f, diameter * 0.045f));
        Gdiplus::Pen darkPen(Gdiplus::Color(210, 31, 39, 46),
                             std::max(2.0f, diameter * 0.035f));
        const float d = static_cast<float>(diameter);
        switch (index) {
            case 0:
                graphics.FillEllipse(&light, d * 0.34f, d * 0.17f, d * 0.32f, d * 0.32f);
                graphics.FillEllipse(&light, d * 0.18f, d * 0.53f, d * 0.64f, d * 0.46f);
                break;
            case 1:
                graphics.FillEllipse(&light, d * 0.31f, d * 0.16f, d * 0.38f, d * 0.38f);
                graphics.FillPie(&dark, d * 0.29f, d * 0.12f, d * 0.42f, d * 0.32f,
                                 180.0f, 180.0f);
                graphics.DrawEllipse(&darkPen, d * 0.34f, d * 0.30f, d * 0.13f, d * 0.10f);
                graphics.DrawEllipse(&darkPen, d * 0.53f, d * 0.30f, d * 0.13f, d * 0.10f);
                graphics.DrawLine(&darkPen, d * 0.47f, d * 0.35f, d * 0.53f, d * 0.35f);
                graphics.FillEllipse(&light, d * 0.17f, d * 0.57f, d * 0.66f, d * 0.43f);
                break;
            case 2:
                graphics.FillEllipse(&light, d * 0.18f, d * 0.23f, d * 0.28f, d * 0.28f);
                graphics.FillEllipse(&light, d * 0.54f, d * 0.23f, d * 0.28f, d * 0.28f);
                graphics.FillEllipse(&light, d * 0.05f, d * 0.57f, d * 0.46f, d * 0.39f);
                graphics.FillEllipse(&light, d * 0.49f, d * 0.57f, d * 0.46f, d * 0.39f);
                break;
            case 3:
                graphics.DrawEllipse(&lightPen, d * 0.20f, d * 0.20f, d * 0.60f, d * 0.60f);
                graphics.FillEllipse(&light, d * 0.34f, d * 0.38f, d * 0.08f, d * 0.08f);
                graphics.FillEllipse(&light, d * 0.58f, d * 0.38f, d * 0.08f, d * 0.08f);
                graphics.DrawArc(&lightPen, d * 0.34f, d * 0.42f, d * 0.32f, d * 0.25f,
                                 20.0f, 140.0f);
                break;
            case 4: {
                const Gdiplus::PointF points[] = {
                    {d * 0.50f, d * 0.14f}, {d * 0.59f, d * 0.39f},
                    {d * 0.85f, d * 0.40f}, {d * 0.64f, d * 0.56f},
                    {d * 0.72f, d * 0.82f}, {d * 0.50f, d * 0.66f},
                    {d * 0.28f, d * 0.82f}, {d * 0.36f, d * 0.56f},
                    {d * 0.15f, d * 0.40f}, {d * 0.41f, d * 0.39f}};
                graphics.FillPolygon(&light, points, static_cast<int>(std::size(points)));
                break;
            }
            case 5:
                graphics.FillEllipse(&light, d * 0.20f, d * 0.20f, d * 0.28f, d * 0.28f);
                graphics.FillRectangle(&light, d * 0.52f, d * 0.20f, d * 0.28f, d * 0.28f);
                graphics.FillRectangle(&light, d * 0.20f, d * 0.55f, d * 0.28f, d * 0.28f);
                graphics.FillEllipse(&light, d * 0.52f, d * 0.55f, d * 0.28f, d * 0.28f);
                break;
        }
    }
    graphics.ResetClip();
    Gdiplus::Pen border(Gdiplus::Color(255, 224, 227, 231), 2.0f);
    graphics.DrawEllipse(&border, 1, 1, diameter - 3, diameter - 3);
    HBITMAP bitmap = nullptr;
    target.GetHBITMAP(Gdiplus::Color(255, 255, 255, 255), &bitmap);
    return bitmap;
}

HBITMAP AvatarUtilsZjx::imageBitmap(const std::string& imagePath, int maxWidth, int maxHeight,
                                    unsigned int frameIndex) {
    if (imagePath.empty() || maxWidth <= 0 || maxHeight <= 0) return nullptr;
    Gdiplus::Image image(wide(imagePath).c_str());
    if (image.GetLastStatus() != Gdiplus::Ok || !image.GetWidth() || !image.GetHeight()) {
        return nullptr;
    }
    const UINT dimensionCount = image.GetFrameDimensionsCount();
    if (dimensionCount > 0) {
        std::vector<GUID> dimensions(dimensionCount);
        if (image.GetFrameDimensionsList(dimensions.data(), dimensionCount) == Gdiplus::Ok) {
            const UINT count = image.GetFrameCount(&dimensions.front());
            if (count > 1) image.SelectActiveFrame(&dimensions.front(), frameIndex % count);
        }
    }
    const double scale = std::min({1.0, static_cast<double>(maxWidth) / image.GetWidth(),
                                  static_cast<double>(maxHeight) / image.GetHeight()});
    const int width = std::max(1, static_cast<int>(image.GetWidth() * scale));
    const int height = std::max(1, static_cast<int>(image.GetHeight() * scale));
    Gdiplus::Bitmap target(width, height, PixelFormat32bppRGB);
    Gdiplus::Graphics graphics(&target);
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    graphics.Clear(Gdiplus::Color(255, 255, 255, 255));
    graphics.DrawImage(&image, Gdiplus::Rect(0, 0, width, height), 0, 0,
                       image.GetWidth(), image.GetHeight(), Gdiplus::UnitPixel);
    HBITMAP bitmap = nullptr;
    target.GetHBITMAP(Gdiplus::Color(255, 255, 255, 255), &bitmap);
    return bitmap;
}

unsigned int AvatarUtilsZjx::frameCount(const std::string& avatarPath) {
    if (avatarPath.rfind("default:", 0) == 0 || avatarPath.empty()) return 1;
    Gdiplus::Image image(wide(avatarPath).c_str());
    if (image.GetLastStatus() != Gdiplus::Ok) return 1;
    const UINT dimensionCount = image.GetFrameDimensionsCount();
    if (!dimensionCount) return 1;
    std::vector<GUID> dimensions(dimensionCount);
    if (image.GetFrameDimensionsList(dimensions.data(), dimensionCount) != Gdiplus::Ok) return 1;
    return std::max(1U, image.GetFrameCount(&dimensions.front()));
}

bool AvatarUtilsZjx::copyBitmap(HWND owner, HBITMAP bitmap) {
    if (!bitmap || !OpenClipboard(owner)) return false;
    EmptyClipboard();
    HBITMAP copy = static_cast<HBITMAP>(CopyImage(bitmap, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION));
    const bool success = copy && SetClipboardData(CF_BITMAP, copy);
    if (!success && copy) DeleteObject(copy);
    CloseClipboard();
    return success;
}

bool AvatarUtilsZjx::saveBitmap(HBITMAP bitmap, const std::wstring& path) {
    if (!bitmap || path.empty()) return false;
    BITMAP data{};
    if (!GetObjectW(bitmap, sizeof(data), &data)) return false;
    BITMAPINFOHEADER header{};
    header.biSize = sizeof(header);
    header.biWidth = data.bmWidth;
    header.biHeight = data.bmHeight;
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biCompression = BI_RGB;
    const DWORD imageSize = static_cast<DWORD>(data.bmWidth * data.bmHeight * 4);
    std::vector<unsigned char> pixels(imageSize);
    HDC dc = GetDC(nullptr);
    BITMAPINFO info{};
    info.bmiHeader = header;
    const int lines = GetDIBits(dc, bitmap, 0, data.bmHeight, pixels.data(), &info, DIB_RGB_COLORS);
    ReleaseDC(nullptr, dc);
    if (!lines) return false;
    BITMAPFILEHEADER fileHeader{};
    fileHeader.bfType = 0x4D42;
    fileHeader.bfOffBits = sizeof(fileHeader) + sizeof(header);
    fileHeader.bfSize = fileHeader.bfOffBits + imageSize;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool success = WriteFile(file, &fileHeader, sizeof(fileHeader), &written, nullptr) &&
                         WriteFile(file, &header, sizeof(header), &written, nullptr) &&
                         WriteFile(file, pixels.data(), imageSize, &written, nullptr);
    CloseHandle(file);
    return success;
}
