// ui.cpp — реализация общих элементов интерфейса
#include "ui.h"
#include <uxtheme.h>
#include <windowsx.h>
#include <cwchar>

int g_dpi = 96;
HINSTANCE g_hInst = nullptr;
Fonts g_fonts{};
int g_editH = 20;
static ULONG_PTR g_gdiplusToken = 0;

static const wchar_t* kFlatBtnClass = L"SgFlatButton";
static const wchar_t* kFormClass = L"SgForm";

COLORREF ToneColor(int tone) {
    switch (tone) {
        case 1: return Theme::Good;
        case 2: return Theme::Ok;
        case 3: return Theme::Warn;
        case 4: return Theme::Bad;
    }
    return Theme::Text;
}

COLORREF Mix(COLORREF a, COLORREF b, double t) {
    auto m = [&](int x, int y) { return (int)(x + (y - x) * t + 0.5); };
    return RGB(m(GetRValue(a), GetRValue(b)), m(GetGValue(a), GetGValue(b)), m(GetBValue(a), GetBValue(b)));
}

static Gdiplus::Color GC(COLORREF c, BYTE a = 255) {
    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}

static void AddRoundRect(Gdiplus::GraphicsPath& p, float x, float y, float w, float h, float r) {
    if (r <= 0.5f) { p.AddRectangle(Gdiplus::RectF(x, y, w, h)); return; }
    float d = std::min(r * 2, std::min(w, h));
    p.AddArc(x, y, d, d, 180, 90);
    p.AddArc(x + w - d, y, d, d, 270, 90);
    p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    p.AddArc(x, y + h - d, d, d, 90, 90);
    p.CloseFigure();
}

void FillRoundRect(HDC dc, const RECT& rc, int radius, COLORREF fill, COLORREF border, BYTE alpha) {
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::GraphicsPath p;
    AddRoundRect(p, rc.left + 0.5f, rc.top + 0.5f, (float)(rc.right - rc.left - 1),
                 (float)(rc.bottom - rc.top - 1), (float)radius);
    Gdiplus::SolidBrush b(GC(fill, alpha));
    g.FillPath(&b, &p);
    if (border != CLR_NONE) {
        Gdiplus::Pen pen(GC(border), 1.0f);
        g.DrawPath(&pen, &p);
    }
}

void FillCircle(HDC dc, int cx, int cy, int r, COLORREF fill) {
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::SolidBrush b(GC(fill));
    g.FillEllipse(&b, (float)(cx - r), (float)(cy - r), (float)(2 * r), (float)(2 * r));
}

void DrawTextIn(HDC dc, const std::wstring& s, RECT rc, HFONT f, COLORREF c, UINT fmt) {
    HGDIOBJ old = SelectObject(dc, f);
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s.c_str(), (int)s.size(), &rc, fmt | DT_NOPREFIX);
    SelectObject(dc, old);
}

int TextWidth(HFONT f, const std::wstring& s) {
    HDC dc = GetDC(nullptr);
    HGDIOBJ old = SelectObject(dc, f);
    SIZE sz{};
    GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &sz);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
    return sz.cx;
}

std::wstring GetText(HWND h) {
    int n = GetWindowTextLengthW(h);
    std::wstring s(n + 1, L'\0');
    GetWindowTextW(h, &s[0], n + 1);
    s.resize(n);
    // обрезаем пробелы по краям
    size_t a = s.find_first_not_of(L" \t"), b = s.find_last_not_of(L" \t");
    return a == std::wstring::npos ? L"" : s.substr(a, b - a + 1);
}

bool ContainsCI(const std::wstring& hay, const std::wstring& needle) {
    if (needle.empty()) return true;
    std::wstring a = hay, b = needle;
    if (!a.empty()) CharLowerBuffW(&a[0], (DWORD)a.size());
    CharLowerBuffW(&b[0], (DWORD)b.size());
    return a.find(b) != std::wstring::npos;
}

HICON MakeAppIcon(int size) {
    Gdiplus::Bitmap bmp(size, size, PixelFormat32bppARGB);
    {
        Gdiplus::Graphics g(&bmp);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));
        Gdiplus::GraphicsPath p;
        AddRoundRect(p, 0, 0, (float)size - 1, (float)size - 1, size * 0.22f);
        Gdiplus::LinearGradientBrush br(Gdiplus::PointF(0, 0), Gdiplus::PointF((float)size, (float)size),
                                        Gdiplus::Color(255, 99, 102, 241), Gdiplus::Color(255, 55, 48, 163));
        g.FillPath(&br, &p);
        Gdiplus::Font f(L"Segoe MDL2 Assets", size * 0.56f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::StringFormat sf;
        sf.SetAlignment(Gdiplus::StringAlignmentCenter);
        sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
        const wchar_t glyph[2] = {0xE7BE, 0};  // «Образование» (шапочка)
        g.DrawString(glyph, 1, &f, Gdiplus::RectF(0, size * 0.04f, (float)size, (float)size), &sf, &white);
    }
    HICON ic = nullptr;
    bmp.GetHICON(&ic);
    return ic;
}

// ----------------------------------------------------------- PaintBuffer ---
PaintBuffer::PaintBuffer(HWND h) : hwnd(h) {
    wndDC = BeginPaint(h, &ps);
    GetClientRect(h, &rc);
    int w = std::max(1L, rc.right), hh = std::max(1L, rc.bottom);
    dc = CreateCompatibleDC(wndDC);
    bmp = CreateCompatibleBitmap(wndDC, w, hh);
    oldBmp = (HBITMAP)SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
}
PaintBuffer::~PaintBuffer() {
    BitBlt(wndDC, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(hwnd, &ps);
}

// ---------------------------------------------------------- Плоская кнопка -
struct BtnData {
    BtnStyle style;
    wchar_t icon;
    COLORREF parentBg;
    bool hot = false, down = false;
};

static LRESULT CALLBACK FlatBtnProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto* d = (BtnData*)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (m) {
        case WM_NCCREATE:
            SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)l)->lpCreateParams);
            break;
        case WM_NCDESTROY:
            delete d;
            SetWindowLongPtrW(h, GWLP_USERDATA, 0);
            break;
        case WM_MOUSEMOVE:
            if (!d->hot) {
                d->hot = true;
                TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0};
                TrackMouseEvent(&t);
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        case WM_MOUSELEAVE:
            d->hot = d->down = false;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_LBUTTONDOWN:
            d->down = true;
            SetCapture(h);
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_LBUTTONUP:
            if (d->down) {
                d->down = false;
                ReleaseCapture();
                POINT pt{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
                RECT rc; GetClientRect(h, &rc);
                bool inside = PtInRect(&rc, pt) != 0;
                if (!inside) d->hot = false;
                InvalidateRect(h, nullptr, FALSE);
                if (inside && IsWindowEnabled(h))
                    SendMessageW(GetParent(h), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(h), BN_CLICKED), (LPARAM)h);
            }
            return 0;
        case WM_CAPTURECHANGED:
            if (d->down) { d->down = false; InvalidateRect(h, nullptr, FALSE); }
            return 0;
        case WM_SETCURSOR:
            SetCursor(LoadCursor(nullptr, IDC_HAND));
            return TRUE;
        case WM_ENABLE:
        case WM_SETTEXT: {
            LRESULT r = DefWindowProcW(h, m, w, l);
            InvalidateRect(h, nullptr, FALSE);
            return r;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PaintBuffer pb(h);
            HBRUSH bgBrush = CreateSolidBrush(d->parentBg);
            FillRect(pb.dc, &pb.rc, bgBrush);
            DeleteObject(bgBrush);

            COLORREF bg, fg, border = CLR_NONE;
            switch (d->style) {
                case BTN_PRIMARY:
                    bg = d->hot ? Theme::AccentHover : Theme::Accent;
                    fg = RGB(255, 255, 255);
                    break;
                case BTN_DANGER:
                    bg = d->hot ? RGB(254, 242, 242) : RGB(255, 255, 255);
                    fg = Theme::Bad;
                    border = RGB(252, 205, 205);
                    break;
                default:
                    bg = d->hot ? RGB(243, 244, 246) : RGB(255, 255, 255);
                    fg = RGB(52, 64, 84);
                    border = RGB(208, 213, 221);
            }
            if (d->down) bg = Mix(bg, RGB(0, 0, 0), 0.08);
            if (!IsWindowEnabled(h)) fg = Mix(fg, bg, 0.55);
            FillRoundRect(pb.dc, pb.rc, S(8), bg, border);

            std::wstring text = GetText(h);
            std::wstring icon = d->icon ? std::wstring(1, d->icon) : L"";
            int iw = icon.empty() ? 0 : TextWidth(g_fonts.icon, icon);
            int tw = TextWidth(g_fonts.bold, text);
            int gap = (iw && tw) ? S(8) : 0;
            int x = (pb.rc.right - (iw + gap + tw)) / 2;
            if (iw) {
                RECT r{x, 0, x + iw, pb.rc.bottom};
                DrawTextIn(pb.dc, icon, r, g_fonts.icon, fg, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
            RECT r{x + iw + gap, 0, pb.rc.right, pb.rc.bottom};
            DrawTextIn(pb.dc, text, r, g_fonts.bold, fg, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            return 0;
        }
    }
    return DefWindowProcW(h, m, w, l);
}

HWND CreateFlatButton(HWND parent, int id, const wchar_t* text, wchar_t icon, BtnStyle style, COLORREF parentBg) {
    auto* d = new BtnData{style, icon, parentBg};
    return CreateWindowExW(0, kFlatBtnClass, text, WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, parent,
                           (HMENU)(INT_PTR)id, g_hInst, d);
}

HWND CreateBoxedEdit(HWND parent, int id, DWORD extraStyle) {
    HWND e = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | extraStyle,
                             0, 0, 0, 0, parent, (HMENU)(INT_PTR)id, g_hInst, nullptr);
    SendMessageW(e, WM_SETFONT, (WPARAM)g_fonts.normal, TRUE);
    return e;
}

void PlaceBoxedEdit(HWND edit, const RECT& box, int leftPad) {
    int h = box.bottom - box.top;
    MoveWindow(edit, box.left + S(leftPad), box.top + (h - g_editH) / 2,
               box.right - box.left - S(leftPad) - S(10), g_editH, TRUE);
}

// Списки без редактирования рисуются вручную (owner-draw): так поле выбора
// получается нужной высоты, а текст — по центру
HWND CreateCombo(HWND parent, int id, bool editable) {
    DWORD style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
                  (editable ? (CBS_DROPDOWN | CBS_AUTOHSCROLL)
                            : (CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS));
    HWND c = CreateWindowExW(0, WC_COMBOBOXW, L"", style, 0, 0, 100, S(320), parent,
                             (HMENU)(INT_PTR)id, g_hInst, nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_fonts.normal, TRUE);
    SendMessageW(c, CB_SETMINVISIBLE, 12, 0);
    return c;
}

void PlaceCombo(HWND cb, int x, int top, int w, int boxH) {
    MoveWindow(cb, x, top, w, S(320), FALSE);
    if (!(GetWindowLongW(cb, GWL_STYLE) & CBS_OWNERDRAWFIXED))  // редактируемый список
        SendMessageW(cb, CB_SETITEMHEIGHT, (WPARAM)-1, boxH - S(8));
    RECT wr; GetWindowRect(cb, &wr);
    int ch = wr.bottom - wr.top;
    SetWindowPos(cb, nullptr, x, top + (boxH - ch) / 2, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

bool HandleComboOwnerDraw(UINT m, LPARAM l, LRESULT& result) {
    if (m == WM_MEASUREITEM) {
        auto* mi = (MEASUREITEMSTRUCT*)l;
        if (mi->CtlType != ODT_COMBOBOX) return false;
        mi->itemHeight = (mi->itemID == (UINT)-1) ? S(30) : S(28);
        result = TRUE;
        return true;
    }
    if (m == WM_DRAWITEM) {
        auto* di = (DRAWITEMSTRUCT*)l;
        if (di->CtlType != ODT_COMBOBOX) return false;
        bool field = (di->itemState & ODS_COMBOBOXEDIT) != 0;
        bool sel = (di->itemState & ODS_SELECTED) != 0;
        COLORREF bg = Theme::Card, fg = Theme::Text;
        if (sel && !field) { bg = Theme::AccentSoft; fg = Theme::Accent; }
        HBRUSH b = CreateSolidBrush(bg);
        FillRect(di->hDC, &di->rcItem, b);
        DeleteObject(b);
        if (di->itemID != (UINT)-1) {
            int n = (int)SendMessageW(di->hwndItem, CB_GETLBTEXTLEN, di->itemID, 0);
            std::wstring s(std::max(0, n) + 1, L'\0');
            SendMessageW(di->hwndItem, CB_GETLBTEXT, di->itemID, (LPARAM)&s[0]);
            s.resize(std::max(0, n));
            RECT r = di->rcItem;
            r.left += S(field ? 6 : 10);
            r.right -= S(4);
            DrawTextIn(di->hDC, s, r, (sel && !field) ? g_fonts.bold : g_fonts.normal, fg);
        }
        result = TRUE;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- Таблица --
void Table::Create(HWND parent, int id) {
    hwnd = CreateWindowExW(0, WC_LISTVIEWW, L"",
                           WS_CHILD | WS_TABSTOP | LVS_REPORT | LVS_OWNERDATA | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                           0, 0, 0, 0, parent, (HMENU)(INT_PTR)id, g_hInst, nullptr);
    ListView_SetExtendedListViewStyle(hwnd, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    SetWindowTheme(hwnd, L"Explorer", nullptr);
    SendMessageW(hwnd, WM_SETFONT, (WPARAM)g_fonts.normal, TRUE);
    // «пустой» список изображений задаёт высоту строки
    HIMAGELIST il = ImageList_Create(1, S(32), ILC_COLOR32, 1, 0);
    ListView_SetImageList(hwnd, il, LVSIL_SMALL);
    HWND header = ListView_GetHeader(hwnd);
    SendMessageW(header, WM_SETFONT, (WPARAM)g_fonts.smallBold, TRUE);
}

void Table::SetColumns(const std::vector<Column>& cols) {
    while (ListView_DeleteColumn(hwnd, 0)) {}
    cols_ = cols;
    sortCol_ = -1;
    sortAsc_ = true;
    for (int i = 0; i < (int)cols.size(); i++) {
        LVCOLUMNW c{};
        c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
        c.fmt = cols[i].fmt;
        c.cx = S(cols[i].width);
        c.pszText = (LPWSTR)cols[i].title.c_str();
        ListView_InsertColumn(hwnd, i, &c);
    }
    FitColumns();
}

void Table::FitColumns() {
    if (cols_.empty()) return;
    RECT rc; GetClientRect(hwnd, &rc);
    int total = 0;
    for (auto& c : cols_) total += S(c.width);
    int avail = rc.right - 2;
    double k = std::max(0.7, (double)avail / total);  // растягиваем или сжимаем под ширину
    int used = 0;
    for (int i = 0; i < (int)cols_.size(); i++) {
        int w = (int)(S(cols_[i].width) * k);
        if (i == (int)cols_.size() - 1 && k > 0.7) w = avail - used;
        ListView_SetColumnWidth(hwnd, i, w);
        used += w;
    }
}

void Table::Move(const RECT& rc) {
    MoveWindow(hwnd, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, TRUE);
    FitColumns();
}

int Table::SelectedId() const {
    int i = ListView_GetNextItem(hwnd, -1, LVNI_SELECTED);
    return (i >= 0 && i < (int)rows_.size()) ? rows_[i].id : -1;
}

void Table::SetRows(std::vector<Row> rows) {
    int prev = SelectedId();
    rows_ = std::move(rows);
    Sort();
    ListView_SetItemState(hwnd, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
    ListView_SetItemCountEx(hwnd, (int)rows_.size(), LVSICF_NOSCROLL);
    for (int i = 0; i < (int)rows_.size(); i++)
        if (rows_[i].id == prev) {
            ListView_SetItemState(hwnd, i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
            break;
        }
    InvalidateRect(hwnd, nullptr, FALSE);
    FitColumns();
}

// Ключ сортировки: даты ДД.ММ.ГГГГ сравниваются как ГГГГММДД
static std::wstring SortKey(const std::wstring& s) {
    if (s.size() == 10 && s[2] == L'.' && s[5] == L'.')
        return s.substr(6, 4) + s.substr(3, 2) + s.substr(0, 2);
    return s;
}
static bool ParseNum(const std::wstring& s, double& v) {
    if (s.empty()) return false;
    wchar_t* end = nullptr;
    v = wcstod(s.c_str(), &end);
    return end && *end == 0;
}

void Table::Sort() {
    if (sortCol_ < 0) return;
    int col = sortCol_;
    bool asc = sortAsc_;
    std::stable_sort(rows_.begin(), rows_.end(), [&](const Row& a, const Row& b) {
        std::wstring x = col < (int)a.cells.size() ? SortKey(a.cells[col]) : L"";
        std::wstring y = col < (int)b.cells.size() ? SortKey(b.cells[col]) : L"";
        double dx, dy;
        bool nx = ParseNum(x, dx), ny = ParseNum(y, dy);
        int cmp;
        if (nx && ny) cmp = dx < dy ? -1 : (dx > dy ? 1 : 0);
        else if (nx != ny) return nx;  // числа — всегда выше пустых значений
        else cmp = CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE, x.c_str(), (int)x.size(),
                                   y.c_str(), (int)y.size(), nullptr, nullptr, 0) - CSTR_EQUAL;
        return asc ? cmp < 0 : cmp > 0;
    });
}

void Table::UpdateSortArrows() {
    HWND header = ListView_GetHeader(hwnd);
    for (int i = 0; i < (int)cols_.size(); i++) {
        HDITEMW it{};
        it.mask = HDI_FORMAT;
        Header_GetItem(header, i, &it);
        it.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);
        if (i == sortCol_) it.fmt |= sortAsc_ ? HDF_SORTUP : HDF_SORTDOWN;
        Header_SetItem(header, i, &it);
    }
}

bool Table::HandleNotify(NMHDR* nm, LRESULT& result) {
    if (!hwnd || nm->hwndFrom != hwnd) return false;
    switch (nm->code) {
        case LVN_GETDISPINFOW: {
            auto* di = (NMLVDISPINFOW*)nm;
            int i = di->item.iItem, sub = di->item.iSubItem;
            if ((di->item.mask & LVIF_TEXT) && i >= 0 && i < (int)rows_.size()) {
                const auto& cells = rows_[i].cells;
                const wchar_t* s = sub < (int)cells.size() ? cells[sub].c_str() : L"";
                wcsncpy_s(di->item.pszText, di->item.cchTextMax, s, _TRUNCATE);
            }
            result = 0;
            return true;
        }
        case NM_CUSTOMDRAW: {
            auto* cd = (NMLVCUSTOMDRAW*)nm;
            switch (cd->nmcd.dwDrawStage) {
                case CDDS_PREPAINT: result = CDRF_NOTIFYITEMDRAW; return true;
                case CDDS_ITEMPREPAINT: result = CDRF_NOTIFYSUBITEMDRAW; return true;
                case CDDS_ITEMPREPAINT | CDDS_SUBITEM: {
                    int i = (int)cd->nmcd.dwItemSpec;
                    bool sel = ListView_GetItemState(hwnd, i, LVIS_SELECTED) != 0;
                    if (!sel) cd->clrTextBk = (i % 2) ? Theme::RowAlt : Theme::Card;
                    bool toned = i < (int)rows_.size() && rows_[i].tone &&
                                 std::find(toneCols.begin(), toneCols.end(), cd->iSubItem) != toneCols.end();
                    cd->clrText = toned ? ToneColor(rows_[i].tone) : Theme::Text;
                    SelectObject(cd->nmcd.hdc, toned ? g_fonts.bold : g_fonts.normal);
                    result = CDRF_NEWFONT;
                    return true;
                }
            }
            result = CDRF_DODEFAULT;
            return true;
        }
        case LVN_COLUMNCLICK: {
            auto* lv = (NMLISTVIEW*)nm;
            int prevId = SelectedId();
            if (sortCol_ == lv->iSubItem) sortAsc_ = !sortAsc_;
            else { sortCol_ = lv->iSubItem; sortAsc_ = true; }
            Sort();
            UpdateSortArrows();
            ListView_SetItemState(hwnd, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
            for (int i = 0; i < (int)rows_.size(); i++)
                if (rows_[i].id == prevId) {
                    ListView_SetItemState(hwnd, i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                    ListView_EnsureVisible(hwnd, i, FALSE);
                    break;
                }
            InvalidateRect(hwnd, nullptr, FALSE);
            result = 0;
            return true;
        }
        case NM_DBLCLK: {
            auto* ia = (NMITEMACTIVATE*)nm;
            if (ia->iItem >= 0 && onActivate) onActivate();
            result = 0;
            return true;
        }
        case NM_RETURN:
            if (SelectedId() >= 0 && onActivate) onActivate();
            result = 0;
            return true;
        case LVN_KEYDOWN: {
            auto* kd = (NMLVKEYDOWN*)nm;
            if (kd->wVKey == VK_DELETE && SelectedId() >= 0 && onDelete) onDelete();
            result = 0;
            return true;
        }
    }
    return false;
}

// ----------------------------------------------------------- Форма ввода ---
struct FormState {
    std::vector<Field>* fields;
    Validator validate;
    std::wstring title, subtitle;
    std::vector<RECT> labelRc, boxRc;
    bool done = false, ok = false;
};

static std::wstring SysTimeToIso(const SYSTEMTIME& t) {
    wchar_t b[16];
    swprintf_s(b, L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay);
    return b;
}

static void ReadFields(FormState* st) {
    for (auto& f : *st->fields) {
        switch (f.kind) {
            case FK_TEXT:
            case FK_NUMBER:
            case FK_PASSWORD:
            case FK_COMBO_EDIT:
                f.value = GetText(f.ctl);
                break;
            case FK_COMBO:
                f.sel = (int)SendMessageW(f.ctl, CB_GETCURSEL, 0, 0);
                f.value = (f.sel >= 0 && f.sel < (int)f.options.size()) ? f.options[f.sel] : L"";
                break;
            case FK_DATE: {
                SYSTEMTIME t{};
                DateTime_GetSystemtime(f.ctl, &t);
                f.value = SysTimeToIso(t);
                break;
            }
        }
    }
}

static LRESULT CALLBACK FormProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto* st = (FormState*)GetWindowLongPtrW(h, GWLP_USERDATA);
    LRESULT od = 0;
    if (HandleComboOwnerDraw(m, l, od)) return od;
    switch (m) {
        case WM_NCCREATE:
            SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)l)->lpCreateParams);
            break;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PaintBuffer pb(h);
            HBRUSH white = CreateSolidBrush(Theme::Card);
            FillRect(pb.dc, &pb.rc, white);
            DeleteObject(white);
            RECT strip{0, 0, pb.rc.right, S(4)};
            HBRUSH acc = CreateSolidBrush(Theme::Accent);
            FillRect(pb.dc, &strip, acc);
            DeleteObject(acc);
            DrawTextIn(pb.dc, st->title, {S(28), S(20), pb.rc.right - S(28), S(48)}, g_fonts.h2, Theme::Text);
            DrawTextIn(pb.dc, st->subtitle, {S(28), S(48), pb.rc.right - S(28), S(70)}, g_fonts.note, Theme::Muted);
            auto& fields = *st->fields;
            HWND focus = GetFocus();
            for (size_t i = 0; i < fields.size(); i++) {
                DrawTextIn(pb.dc, fields[i].label, st->labelRc[i], g_fonts.smallBold, RGB(55, 65, 81));
                const RECT& b = st->boxRc[i];
                if (b.right > b.left) {
                    bool f = focus == fields[i].ctl;
                    if (f) {
                        RECT ring = b;
                        InflateRect(&ring, S(3), S(3));
                        FillRoundRect(pb.dc, ring, S(11), Theme::AccentSoft);
                    }
                    FillRoundRect(pb.dc, b, S(8), Theme::Card, f ? Theme::Accent : RGB(208, 213, 221));
                }
            }
            // разделитель над кнопками
            RECT sep{0, pb.rc.bottom - S(76), pb.rc.right, pb.rc.bottom - S(75)};
            HBRUSH br = CreateSolidBrush(Theme::Border);
            FillRect(pb.dc, &sep, br);
            DeleteObject(br);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(w), code = HIWORD(w);
            if (id == IDOK) {
                ReadFields(st);
                std::wstring err = st->validate ? st->validate(*st->fields) : L"";
                if (!err.empty()) {
                    MessageBoxW(h, err.c_str(), L"Проверьте данные", MB_OK | MB_ICONWARNING);
                } else {
                    st->ok = true;
                    st->done = true;
                }
                return 0;
            }
            if (id == IDCANCEL) {
                st->done = true;
                return 0;
            }
            if (code == EN_SETFOCUS || code == EN_KILLFOCUS) InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        case WM_CLOSE:
            st->done = true;
            return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

void RunModalLoop(HWND owner, HWND wnd, const bool& done) {
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(wnd, SW_SHOW);
    MSG msg;
    bool quit = false;
    WPARAM quitCode = 0;
    while (!done) {
        if (GetMessageW(&msg, nullptr, 0, 0) <= 0) {
            quit = true;
            quitCode = msg.wParam;
            break;
        }
        if (!IsDialogMessageW(wnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (owner) {
        EnableWindow(owner, TRUE);
        SetActiveWindow(owner);
    }
    DestroyWindow(wnd);
    if (quit) PostQuitMessage((int)quitCode);
}

bool RunForm(HWND owner, const std::wstring& title, const std::wstring& subtitle,
             std::vector<Field>& fields, Validator validate, const wchar_t* okText) {
    FormState st;
    st.fields = &fields;
    st.validate = std::move(validate);
    st.title = title;
    st.subtitle = subtitle;

    const int pad = S(28), width = S(480), ctlH = S(36);
    int y = S(88);
    for (size_t i = 0; i < fields.size(); i++) {
        st.labelRc.push_back({pad, y, width - pad, y + S(20)});
        y += S(24);
        st.boxRc.push_back({pad, y, width - pad, y + ctlH});
        y += ctlH + S(14);
    }
    int clientH = y + S(10) + S(76);

    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    DWORD ex = WS_EX_DLGMODALFRAME;
    RECT wr{0, 0, width, clientH};
    AdjustWindowRectEx(&wr, style, FALSE, ex);
    RECT orc;
    if (owner) GetWindowRect(owner, &orc);
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &orc, 0);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    int x = orc.left + (orc.right - orc.left - ww) / 2, yy = orc.top + (orc.bottom - orc.top - wh) / 2;
    if (!owner) ex |= WS_EX_APPWINDOW;  // самостоятельное окно — видно на панели задач

    HWND hwnd = CreateWindowExW(ex, kFormClass, title.c_str(), style, x, yy, ww, wh, owner, nullptr, g_hInst, &st);

    for (size_t i = 0; i < fields.size(); i++) {
        Field& f = fields[i];
        RECT& b = st.boxRc[i];
        switch (f.kind) {
            case FK_TEXT:
            case FK_NUMBER:
            case FK_PASSWORD:
                f.ctl = CreateBoxedEdit(hwnd, 1000 + (int)i,
                                        f.kind == FK_NUMBER ? ES_NUMBER : (f.kind == FK_PASSWORD ? ES_PASSWORD : 0));
                SetWindowTextW(f.ctl, f.value.c_str());
                PlaceBoxedEdit(f.ctl, b);
                if (f.kind == FK_NUMBER) SendMessageW(f.ctl, EM_SETLIMITTEXT, 3, 0);
                break;
            case FK_COMBO:
            case FK_COMBO_EDIT: {
                f.ctl = CreateCombo(hwnd, 1000 + (int)i, f.kind == FK_COMBO_EDIT);
                for (auto& o : f.options) SendMessageW(f.ctl, CB_ADDSTRING, 0, (LPARAM)o.c_str());
                PlaceCombo(f.ctl, b.left, b.top, b.right - b.left, ctlH);
                if (f.kind == FK_COMBO) SendMessageW(f.ctl, CB_SETCURSEL, f.sel, 0);
                else SetWindowTextW(f.ctl, f.value.c_str());
                b = RECT{0, 0, 0, 0};  // рамку рисует сам элемент
                break;
            }
            case FK_DATE: {
                f.ctl = CreateWindowExW(0, DATETIMEPICK_CLASSW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | DTS_SHORTDATEFORMAT,
                                        b.left, b.top, b.right - b.left, ctlH, hwnd, (HMENU)(INT_PTR)(1000 + i), g_hInst, nullptr);
                SendMessageW(f.ctl, WM_SETFONT, (WPARAM)g_fonts.normal, TRUE);
                SYSTEMTIME t{};
                GetLocalTime(&t);
                if (f.value.size() == 10) {
                    t.wYear = (WORD)_wtoi(f.value.substr(0, 4).c_str());
                    t.wMonth = (WORD)_wtoi(f.value.substr(5, 2).c_str());
                    t.wDay = (WORD)_wtoi(f.value.substr(8, 2).c_str());
                }
                DateTime_SetSystemtime(f.ctl, GDT_VALID, &t);
                b = RECT{0, 0, 0, 0};
                break;
            }
        }
    }

    int by = clientH - S(58);
    HWND ok = CreateFlatButton(hwnd, IDOK, okText, wcscmp(okText, L"Сохранить") == 0 ? 0xE74E : 0, BTN_PRIMARY, Theme::Card);
    HWND cancel = CreateFlatButton(hwnd, IDCANCEL, L"Отмена", 0, BTN_SECONDARY, Theme::Card);
    MoveWindow(ok, width - pad - S(150), by, S(150), S(40), FALSE);
    MoveWindow(cancel, width - pad - S(150) - S(12) - S(120), by, S(120), S(40), FALSE);

    ShowWindow(hwnd, SW_SHOW);
    if (!fields.empty()) {
        SetFocus(fields[0].ctl);
        if (fields[0].kind == FK_TEXT) SendMessageW(fields[0].ctl, EM_SETSEL, 0, -1);
    }
    RunModalLoop(owner, hwnd, st.done);
    return st.ok;
}

// ------------------------------------------------------------ Инициализация
static HFONT MakeFont(const wchar_t* face, double pt, int weight) {
    LOGFONTW lf{};
    lf.lfHeight = -(int)(pt * g_dpi / 72.0 + 0.5);
    lf.lfWeight = weight;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    wcscpy_s(lf.lfFaceName, face);
    return CreateFontIndirectW(&lf);
}

void InitUi(HINSTANCE hInst) {
    g_hInst = hInst;
    Gdiplus::GdiplusStartupInput in;
    Gdiplus::GdiplusStartup(&g_gdiplusToken, &in, nullptr);

    HDC dc = GetDC(nullptr);
    g_dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(nullptr, dc);

    g_fonts.normal = MakeFont(L"Segoe UI", 10, FW_NORMAL);
    g_fonts.bold = MakeFont(L"Segoe UI Semibold", 10, FW_SEMIBOLD);
    g_fonts.note = MakeFont(L"Segoe UI", 9, FW_NORMAL);
    g_fonts.smallBold = MakeFont(L"Segoe UI Semibold", 9, FW_SEMIBOLD);
    g_fonts.title = MakeFont(L"Segoe UI Semibold", 20, FW_SEMIBOLD);
    g_fonts.h2 = MakeFont(L"Segoe UI Semibold", 13, FW_SEMIBOLD);
    g_fonts.big = MakeFont(L"Segoe UI Semibold", 22, FW_SEMIBOLD);
    g_fonts.icon = MakeFont(L"Segoe MDL2 Assets", 11, FW_NORMAL);
    g_fonts.iconLarge = MakeFont(L"Segoe MDL2 Assets", 17, FW_NORMAL);

    HDC sdc = GetDC(nullptr);
    HGDIOBJ old = SelectObject(sdc, g_fonts.normal);
    TEXTMETRICW tm;
    GetTextMetricsW(sdc, &tm);
    g_editH = tm.tmHeight + S(2);
    SelectObject(sdc, old);
    ReleaseDC(nullptr, sdc);

    WNDCLASSEXW wc{sizeof(wc)};
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpfnWndProc = FlatBtnProc;
    wc.lpszClassName = kFlatBtnClass;
    RegisterClassExW(&wc);

    wc.lpfnWndProc = FormProc;
    wc.lpszClassName = kFormClass;
    wc.hIcon = MakeAppIcon(32);
    RegisterClassExW(&wc);
}

void ShutdownUi() {
    HFONT* all[] = {&g_fonts.normal, &g_fonts.bold, &g_fonts.note, &g_fonts.smallBold, &g_fonts.title,
                    &g_fonts.h2, &g_fonts.big, &g_fonts.icon, &g_fonts.iconLarge};
    for (auto* f : all) DeleteObject(*f);
    Gdiplus::GdiplusShutdown(g_gdiplusToken);
}
