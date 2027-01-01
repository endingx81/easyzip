#pragma once

// clearMax v1.39 style design refresh (2027-01-01):
// Keep the existing UI structure, layout, click areas and rendering
// protections exactly as they are. Only colors change: white background,
// blue primary buttons, and dark areas (toolbar/status/tab strip/splitter)
// become light gray. Custom drawing is double-buffered and invalidates
// only the changed control, never exposing an erased intermediate frame.

#include <windows.h>
#include <commctrl.h>
#include <uxtheme.h>

#pragma comment(lib, "uxtheme.lib")

namespace EasyZip
{
namespace UiTheme
{
    inline constexpr COLORREF kBackground    = RGB(255, 255, 255);
    inline constexpr COLORREF kLightGray     = RGB(243, 244, 246);
    inline constexpr COLORREF kSplitterGray  = RGB(229, 231, 235);
    inline constexpr COLORREF kBorder        = RGB(209, 213, 219);
    inline constexpr COLORREF kText          = RGB(31, 41, 55);
    inline constexpr COLORREF kMutedText     = RGB(107, 114, 128);
    inline constexpr COLORREF kPrimary       = RGB(37, 99, 235);
    inline constexpr COLORREF kPrimaryHover  = RGB(29, 78, 216);
    inline constexpr COLORREF kPrimaryPress  = RGB(30, 64, 175);
    inline constexpr COLORREF kSecondaryHover = RGB(239, 246, 255);
    inline constexpr COLORREF kSecondaryPress = RGB(219, 234, 254);
    inline constexpr COLORREF kDisabledFill  = RGB(243, 244, 246);
    inline constexpr COLORREF kDisabledText  = RGB(156, 163, 175);

    inline HBRUSH BrushFor(COLORREF color)
    {
        // One brush per color, created once and kept for the process
        // lifetime (a handful of GDI objects, same pattern as a class brush).
        struct Entry { COLORREF color; HBRUSH brush; };
        static Entry entries[8] = {};
        static int count = 0;
        for (int i = 0; i < count; ++i)
        {
            if (entries[i].color == color) return entries[i].brush;
        }
        HBRUSH brush = CreateSolidBrush(color);
        if (count < 8)
        {
            entries[count++] = { color, brush };
        }
        return brush;
    }

    inline HBRUSH WhiteBrush()     { return BrushFor(kBackground); }
    inline HBRUSH LightGrayBrush() { return BrushFor(kLightGray); }
    inline HBRUSH SplitterBrush()  { return BrushFor(kSplitterGray); }

    // WM_ERASEBKGND for a white window/dialog. The fill color matches
    // the final background, so no intermediate frame is ever visible.
    // (The main window also has WS_CLIPCHILDREN, so there this only
    // fills the exposed navigation strip.)
    inline BOOL EraseWhite(HWND hWnd, HDC hdc)
    {
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(hdc, &rc, WhiteBrush());
        return TRUE;
    }

    // WM_CTLCOLOR* handler shared by the dialogs and the main window.
    // Returns the brush to use, or NULL if the message is not handled.
    inline INT_PTR HandleCtlColor(UINT msg, WPARAM wParam)
    {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        switch (msg)
        {
        case WM_CTLCOLORDLG:
            // Opaque white: themed checkboxes draw their background from
            // the parent dialog brush, so a transparent/null brush here
            // left COLOR_BTNFACE gray rectangles behind them.
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, kBackground);
            SetTextColor(hdc, kText);
            return reinterpret_cast<INT_PTR>(WhiteBrush());
        case WM_CTLCOLORSTATIC:
            // Opaque white: transparent statics do not erase their old
            // text, so frequently updated labels (progress status/speed)
            // overprinted themselves. Settings uses its own transparent
            // handler over the theme texture instead.
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, kBackground);
            SetTextColor(hdc, kText);
            return reinterpret_cast<INT_PTR>(WhiteBrush());
        case WM_CTLCOLORBTN:
            // Checkboxes: opaque white to match the dialog/tab page.
            // Transparent here let the theme paint a light-gray parent
            // background rectangle behind each checkbox.
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, kBackground);
            SetTextColor(hdc, kText);
            return reinterpret_cast<INT_PTR>(WhiteBrush());
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX:
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, kBackground);
            SetTextColor(hdc, kText);
            return reinterpret_cast<INT_PTR>(WhiteBrush());
        default:
            return 0;
        }
    }

    // ---- Owner-drawn push buttons (same window, same rect, same clicks) ----

    inline const wchar_t* PrimaryProp() { return L"EasyZipUiPrimary"; }
    inline const wchar_t* HoverProp()   { return L"EasyZipUiHover"; }
    inline const wchar_t* ParentBgProp() { return L"EasyZipUiParentBg"; }

    inline LRESULT CALLBACK ButtonSubclassProc(HWND hWnd, UINT msg, WPARAM wParam,
                                               LPARAM lParam, UINT_PTR, DWORD_PTR)
    {
        switch (msg)
        {
        case WM_MOUSEMOVE:
        {
            if (!GetPropW(hWnd, HoverProp()))
            {
                SetPropW(hWnd, HoverProp(), reinterpret_cast<HANDLE>(1));
                TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hWnd, 0 };
                TrackMouseEvent(&tme);
                InvalidateRect(hWnd, NULL, FALSE);
            }
            break;
        }
        case WM_MOUSELEAVE:
            RemovePropW(hWnd, HoverProp());
            InvalidateRect(hWnd, NULL, FALSE);
            break;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        {
            LRESULT r = DefSubclassProc(hWnd, msg, wParam, lParam);
            InvalidateRect(hWnd, NULL, FALSE);
            return r;
        }
        case WM_NCDESTROY:
            RemovePropW(hWnd, PrimaryProp());
            RemovePropW(hWnd, HoverProp());
            RemovePropW(hWnd, ParentBgProp());
            RemoveWindowSubclass(hWnd, ButtonSubclassProc, 1);
            break;
        }
        return DefSubclassProc(hWnd, msg, wParam, lParam);
    }

    // Convert a native push button to owner-drawn in place. The control
    // keeps its ID, position, size, tab stop and click behavior; only the
    // painting changes.
    inline void StyleButton(HWND hButton, bool primary, bool parentBg = false)
    {
        if (!hButton) return;
        LONG_PTR style = GetWindowLongPtrW(hButton, GWL_STYLE);
        style = (style & ~BS_TYPEMASK) | BS_OWNERDRAW;
        SetWindowLongPtrW(hButton, GWL_STYLE, style);
        SetPropW(hButton, PrimaryProp(), reinterpret_cast<HANDLE>(static_cast<INT_PTR>(primary ? 1 : 0)));
        SetPropW(hButton, ParentBgProp(), reinterpret_cast<HANDLE>(static_cast<INT_PTR>(parentBg ? 1 : 0)));
        SetWindowSubclass(hButton, ButtonSubclassProc, 1, 0);
        InvalidateRect(hButton, NULL, FALSE);
    }

    struct StyleDialogButtonsCtx { int primaryId; RECT tabRect; bool hasTab; };

    inline BOOL CALLBACK StyleDialogButtonsProc(HWND hChild, LPARAM lParam)
    {
        StyleDialogButtonsCtx* ctx = reinterpret_cast<StyleDialogButtonsCtx*>(lParam);
        int primaryId = ctx->primaryId;
        wchar_t cls[32] = { 0 };
        GetClassNameW(hChild, cls, _countof(cls));
        if (lstrcmpiW(cls, L"Button") == 0)
        {
            LONG_PTR style = GetWindowLongPtrW(hChild, GWL_STYLE);
            LONG_PTR type = style & BS_TYPEMASK;
            if (!ctx->hasTab &&
                (type == BS_CHECKBOX || type == BS_AUTOCHECKBOX ||
                 type == BS_RADIOBUTTON || type == BS_AUTORADIOBUTTON ||
                 type == BS_3STATE || type == BS_AUTO3STATE))
            {
                // Themed checkboxes paint a COLOR_BTNFACE parent
                // background rectangle, which shows as a gray patch on
                // the white dialog. Without the theme they use the
                // WM_CTLCOLORBTN white brush. (Settings keeps the theme:
                // its tab-page texture matches the checkbox background.)
                SetWindowTheme(hChild, L"", L"");
                InvalidateRect(hChild, NULL, TRUE);
            }
            if (type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON)
            {
                bool parentBg = false;
                if (ctx->hasTab)
                {
                    RECT rcBtn;
                    GetWindowRect(hChild, &rcBtn);
                    POINT center = { (rcBtn.left + rcBtn.right) / 2,
                                     (rcBtn.top + rcBtn.bottom) / 2 };
                    parentBg = PtInRect(&ctx->tabRect, center) != FALSE;
                }
                StyleButton(hChild, GetDlgCtrlID(hChild) == primaryId, parentBg);
            }
        }
        return TRUE;
    }

    // Apply the white theme to a dialog: restyle every push button
    // (primaryId gets the blue fill). The
    // dialog's default button (Enter key) is preserved explicitly because
    // BS_DEFPUSHBUTTON is replaced by BS_OWNERDRAW.
    inline void ApplyDialogTheme(HWND hDlg, int primaryId)
    {
        StyleDialogButtonsCtx ctx = { primaryId, { 0, 0, 0, 0 }, false };
        // Find a tab control (Settings) so buttons on its page can draw
        // the page background at their rounded corners.
        for (HWND hChild = GetWindow(hDlg, GW_CHILD); hChild;
             hChild = GetWindow(hChild, GW_HWNDNEXT))
        {
            wchar_t cls[32] = { 0 };
            GetClassNameW(hChild, cls, _countof(cls));
            if (lstrcmpiW(cls, L"SysTabControl32") == 0)
            {
                GetWindowRect(hChild, &ctx.tabRect);
                ctx.hasTab = true;
                break;
            }
        }
        EnumChildWindows(hDlg, StyleDialogButtonsProc,
                         reinterpret_cast<LPARAM>(&ctx));
        if (primaryId != 0)
        {
            SendMessageW(hDlg, DM_SETDEFID, static_cast<WPARAM>(primaryId), 0);
        }
    }

    // WM_DRAWITEM handler. Returns TRUE when the item was a themed button.
    // Painting is double-buffered: the whole button is composed in a
    // memory DC and copied once, so no erased/partial frame is shown.
    inline BOOL HandleDrawItem(LPARAM lParam)
    {
        DRAWITEMSTRUCT* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
        if (!dis || dis->CtlType != ODT_BUTTON) return FALSE;
        HWND hButton = dis->hwndItem;
        if (!hButton) return FALSE;
        // Only buttons we converted carry the prop (value may be 0 for
        // secondary, so presence is tracked by the subclass + style).
        LONG_PTR style = GetWindowLongPtrW(hButton, GWL_STYLE);
        if ((style & BS_TYPEMASK) != BS_OWNERDRAW) return FALSE;

        const bool primary = GetPropW(hButton, PrimaryProp()) != NULL;
        const bool hover = GetPropW(hButton, HoverProp()) != NULL;
        const bool pressed = (dis->itemState & ODS_SELECTED) != 0;
        const bool disabled = (dis->itemState & (ODS_DISABLED | ODS_GRAYED)) != 0;
        const bool focused = (dis->itemState & ODS_FOCUS) != 0 &&
                             (dis->itemState & ODS_NOFOCUSRECT) == 0;

        RECT rc = dis->rcItem;
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0) return TRUE;

        HDC hdcMem = CreateCompatibleDC(dis->hDC);
        HBITMAP hBmp = CreateCompatibleBitmap(dis->hDC, w, h);
        HBITMAP hOldBmp = static_cast<HBITMAP>(SelectObject(hdcMem, hBmp));

        RECT rcMem = { 0, 0, w, h };
        FillRect(hdcMem, &rcMem, WhiteBrush());
        // Rounded corners show the parent background (the Settings tab
        // page for buttons on it, white elsewhere), never a square patch.
        if (GetPropW(hButton, ParentBgProp()) != NULL)
        {
            DrawThemeParentBackground(hButton, hdcMem, &rcMem);
        }

        COLORREF fill, border, textColor;
        if (disabled)
        {
            fill = kDisabledFill;
            border = kBorder;
            textColor = kDisabledText;
        }
        else if (primary)
        {
            fill = pressed ? kPrimaryPress : (hover ? kPrimaryHover : kPrimary);
            border = fill;
            textColor = RGB(255, 255, 255);
        }
        else
        {
            fill = pressed ? kSecondaryPress : (hover ? kSecondaryHover : kBackground);
            border = (hover || pressed) ? kPrimary : kBorder;
            textColor = kText;
        }

        UINT dpi = GetDpiForWindow(hButton);
        int radius = MulDiv(6, static_cast<int>(dpi), 96);
        if (radius < 2) radius = 2;

        HBRUSH hFill = CreateSolidBrush(fill);
        HPEN hPen = CreatePen(PS_SOLID, 1, border);
        HBRUSH hOldBrush = static_cast<HBRUSH>(SelectObject(hdcMem, hFill));
        HPEN hOldPen = static_cast<HPEN>(SelectObject(hdcMem, hPen));
        RoundRect(hdcMem, 0, 0, w, h, radius * 2, radius * 2);
        SelectObject(hdcMem, hOldBrush);
        SelectObject(hdcMem, hOldPen);
        DeleteObject(hFill);
        DeleteObject(hPen);

        wchar_t text[256] = { 0 };
        GetWindowTextW(hButton, text, _countof(text));
        HFONT hFont = reinterpret_cast<HFONT>(SendMessageW(hButton, WM_GETFONT, 0, 0));
        HFONT hOldFont = hFont ? static_cast<HFONT>(SelectObject(hdcMem, hFont)) : NULL;
        SetBkMode(hdcMem, TRANSPARENT);
        SetTextColor(hdcMem, textColor);
        UINT dtFlags = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
        if (dis->itemState & ODS_NOACCEL) dtFlags |= DT_HIDEPREFIX;
        DrawTextW(hdcMem, text, -1, &rcMem, dtFlags);
        if (hOldFont) SelectObject(hdcMem, hOldFont);

        if (focused && !disabled)
        {
            RECT rcFocus = rcMem;
            int inset = MulDiv(3, static_cast<int>(dpi), 96);
            if (inset < 2) inset = 2;
            InflateRect(&rcFocus, -inset, -inset);
            // DrawFocusRect XORs against the fill; on the blue primary
            // button that stays visible, same as the native cue.
            DrawFocusRect(hdcMem, &rcFocus);
        }

        BitBlt(dis->hDC, rc.left, rc.top, w, h, hdcMem, 0, 0, SRCCOPY);
        SelectObject(hdcMem, hOldBmp);
        DeleteObject(hBmp);
        DeleteDC(hdcMem);
        return TRUE;
    }

    // ---- Edit text vertical centering ----

    inline int EditLineHeight(HWND hEdit)
    {
        HDC hdc = GetDC(hEdit);
        HFONT hFont = reinterpret_cast<HFONT>(SendMessageW(hEdit, WM_GETFONT, 0, 0));
        HFONT hOld = hFont ? static_cast<HFONT>(SelectObject(hdc, hFont)) : NULL;
        TEXTMETRICW tm = { 0 };
        GetTextMetricsW(hdc, &tm);
        if (hOld) SelectObject(hdc, hOld);
        ReleaseDC(hEdit, hdc);
        return tm.tmHeight;
    }

    // Single-line edits ignore the top of EM_SETRECT, so for dialog edits
    // (including password fields, which cannot be multiline) the box
    // height is fitted to the font and the box is re-centered on its
    // original center line. Width, left edge and label alignment stay.
    inline void FitEditHeightToFont(HWND hEdit)
    {
        if (!hEdit) return;
        HWND hParent = GetParent(hEdit);
        RECT rc;
        GetWindowRect(hEdit, &rc);
        POINT tl = { rc.left, rc.top };
        ScreenToClient(hParent, &tl);
        int width = rc.right - rc.left;
        int oldHeight = rc.bottom - rc.top;
        int lineHeight = EditLineHeight(hEdit);
        UINT dpi = GetDpiForWindow(hEdit);
        int padding = MulDiv(6, static_cast<int>(dpi), 96);
        if (padding < 4) padding = 4;
        int newHeight = lineHeight + padding;
        if (newHeight >= oldHeight) return;
        int newTop = tl.y + (oldHeight - newHeight) / 2;
        MoveWindow(hEdit, tl.x, newTop, width, newHeight, TRUE);
    }

    // For a multiline edit (the read-only address bar, created with
    // ES_MULTILINE), center the single line of text with EM_SETRECT and
    // keep it centered across resizes. The control rect and click area
    // do not change.
    inline void CenterMultilineEditText(HWND hEdit)
    {
        if (!hEdit) return;
        RECT rcClient;
        GetClientRect(hEdit, &rcClient);
        int lineHeight = EditLineHeight(hEdit);
        int top = (rcClient.bottom - lineHeight) / 2;
        if (top < 0) top = 0;
        DWORD margins = static_cast<DWORD>(SendMessageW(hEdit, EM_GETMARGINS, 0, 0));
        int leftMargin = LOWORD(margins);
        int rightMargin = HIWORD(margins);
        RECT rcFmt = { leftMargin, top,
                       rcClient.right - rightMargin, top + lineHeight };
        SendMessageW(hEdit, EM_SETRECT, 0, reinterpret_cast<LPARAM>(&rcFmt));
    }

    inline LRESULT CALLBACK CenteredEditSubclassProc(HWND hWnd, UINT msg, WPARAM wParam,
                                                     LPARAM lParam, UINT_PTR, DWORD_PTR)
    {
        if (msg == WM_ERASEBKGND)
        {
            // A multiline edit only paints inside its formatting rect;
            // the strips above/below it keep whatever was there before
            // (splitter/list trails after layout moves). Fill the whole
            // client area with the final white background ourselves.
            return EraseWhite(hWnd, reinterpret_cast<HDC>(wParam));
        }
        LRESULT r = DefSubclassProc(hWnd, msg, wParam, lParam);
        if (msg == WM_SIZE || msg == WM_SETFONT || msg == WM_WINDOWPOSCHANGED)
        {
            CenterMultilineEditText(hWnd);
        }
        else if (msg == WM_NCDESTROY)
        {
            RemoveWindowSubclass(hWnd, CenteredEditSubclassProc, 2);
        }
        return r;
    }

    inline void MakeEditTextCentered(HWND hEdit)
    {
        if (!hEdit) return;
        SetWindowSubclass(hEdit, CenteredEditSubclassProc, 2, 0);
        CenterMultilineEditText(hEdit);
    }
}
}
