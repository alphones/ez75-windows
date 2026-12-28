#include "candidate_window.h"
#include "resource.h"
#include "window_layout.h"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>

using ez75::EzMode;
using ez75::EzUiSnapshot;
using ez75::tsf::CandidateWindow;
using ez75::tsf::CaretPlacementInput;
using ez75::tsf::computeCandidateWindowPos;

namespace {

void testIcoFile(const wchar_t *icoPath) {
    std::ifstream in(icoPath, std::ios::binary | std::ios::ate);
    assert(in.is_open());
    const std::streamsize size = in.tellg();
    assert(size > 6 + 5 * 16);
    in.seekg(0, std::ios::beg);

    std::vector<uint8_t> buf(static_cast<size_t>(size));
    assert(in.read(reinterpret_cast<char *>(buf.data()), size));

    uint16_t reserved = 0, type = 0, count = 0;
    std::memcpy(&reserved, buf.data(), 2);
    std::memcpy(&type, buf.data() + 2, 2);
    std::memcpy(&count, buf.data() + 4, 2);
    assert(reserved == 0 && type == 1 && count == 5);

    const uint8_t expectedDims[5] = {16, 22, 24, 48, 64};
    const uint8_t pngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};

    for (size_t i = 0; i < 5; ++i) {
        const size_t entryOff = 6 + i * 16;
        assert(buf[entryOff] == expectedDims[i]);
        assert(buf[entryOff + 1] == expectedDims[i]);
        uint32_t bytesInRes = 0, imgOff = 0;
        std::memcpy(&bytesInRes, buf.data() + entryOff + 8, 4);
        std::memcpy(&imgOff, buf.data() + entryOff + 12, 4);
        assert(imgOff + bytesInRes <= buf.size());
        assert(std::memcmp(buf.data() + imgOff, pngSig, 8) == 0);
    }
}

void testWindowPlacement() {
    // Normal placement below caret
    {
        CaretPlacementInput in;
        in.caretPx = {100, 100, 102, 120};
        in.workAreaPx = {0, 0, 1920, 1040};
        in.winWidthPx = 220;
        in.winHeightPx = 300;
        in.gapPx = 4;
        POINT pt = computeCandidateWindowPos(in);
        assert(pt.x == 100 && pt.y == 124);
    }

    // Bottom overflow flips above caret
    {
        CaretPlacementInput in;
        in.caretPx = {100, 900, 102, 920};
        in.workAreaPx = {0, 0, 1920, 1040};
        in.winWidthPx = 220;
        in.winHeightPx = 300;
        in.gapPx = 4;
        POINT pt = computeCandidateWindowPos(in);
        assert(pt.x == 100 && pt.y == 900 - 4 - 300);
    }

    // Right overflow clamps to right edge
    {
        CaretPlacementInput in;
        in.caretPx = {1850, 100, 1852, 120};
        in.workAreaPx = {0, 0, 1920, 1040};
        in.winWidthPx = 220;
        in.winHeightPx = 300;
        in.gapPx = 4;
        POINT pt = computeCandidateWindowPos(in);
        assert(pt.x == 1920 - 220 && pt.y == 124);
    }

    // Secondary monitor with negative X work area
    {
        CaretPlacementInput in;
        in.caretPx = {-50, 100, -48, 120};
        in.workAreaPx = {-1920, 0, 0, 1080};
        in.winWidthPx = 220;
        in.winHeightPx = 300;
        in.gapPx = 4;
        POINT pt = computeCandidateWindowPos(in);
        assert(pt.x == -220 && pt.y == 124);
    }

    // Oversized window clamps inside top..bottom
    {
        CaretPlacementInput in;
        in.caretPx = {10, 50, 12, 70};
        in.workAreaPx = {0, 0, 800, 200};
        in.winWidthPx = 220;
        in.winHeightPx = 300;
        in.gapPx = 4;
        POINT pt = computeCandidateWindowPos(in);
        assert(pt.x == 10 && pt.y == 0);
    }
}

void testDllEmbeddedIcon(const wchar_t *dllPath) {
    HMODULE hRes = LoadLibraryExW(dllPath, nullptr, LOAD_LIBRARY_AS_DATAFILE);
    assert(hRes != nullptr);
    HICON hIcon = static_cast<HICON>(
        LoadImageW(hRes, MAKEINTRESOURCEW(IDI_EZ75_ICON), IMAGE_ICON, 16, 16,
                   0));
    assert(hIcon != nullptr);
    DestroyIcon(hIcon);
    FreeLibrary(hRes);
}

void testCandidateWindowLifecycle() {
    CandidateWindow win;
    assert(win.create(GetModuleHandleW(nullptr)));
    assert(win.hwnd() != nullptr);
    assert(!win.isVisible());

    EzUiSnapshot ui;
    ui.mode = EzMode::SHOWING;
    ui.showCandidateWindow = true;
    ui.pageItems = {{"電", {}}, {"雹", {}}, {"電腦", {}}};
    ui.currentPage = 0;
    ui.totalPages = 2;
    ui.cursorInPage = 0;
    ui.auxDownUtf8 = "雨Ｌ 6'";

    RECT caret{200, 200, 201, 220};
    win.updateAndShow(ui, caret);
    assert(win.isVisible());

    // Hint-only ENGLISH mode snapshot
    EzUiSnapshot engUi;
    engUi.mode = EzMode::ENGLISH;
    engUi.showCandidateWindow = true;
    engUi.auxDownUtf8 = "英文模式（Enter/Space 送出，Esc 取消）";
    win.updateAndShow(engUi, caret);
    assert(win.isVisible());

    win.hide();
    assert(!win.isVisible());
    win.destroy();
    assert(win.hwnd() == nullptr);
}

void testModeTextIcons() {
    for (wchar_t ch : {L'輕', L'英'}) {
        HICON hIcon = ez75::tsf::createModeTextIcon(ch, 24);
        assert(hIcon != nullptr);
        ICONINFO ii{};
        assert(GetIconInfo(hIcon, &ii));
        if (ii.hbmMask != nullptr) {
            DeleteObject(ii.hbmMask);
        }
        if (ii.hbmColor != nullptr) {
            DeleteObject(ii.hbmColor);
        }
        DestroyIcon(hIcon);
    }
}

} // namespace

int wmain(int argc, wchar_t **argv) {
    assert(argc >= 3);
    testIcoFile(argv[2]);
    testWindowPlacement();
    testDllEmbeddedIcon(argv[1]);
    testModeTextIcons();
    testCandidateWindowLifecycle();
    std::cout << "All ez75 TSF UI & icon tests passed.\n";
    return 0;
}
