// print.cpp — вывод таблиц на печать с разбивкой на страницы
#include "print.h"
#include <commdlg.h>
#include <cmath>

namespace {

// Все размеры считаются в миллиметрах и переводятся в точки устройства
struct Metrics {
    int dpiY, pageW, pageH;
    int left, right, top, bottom;
    int rowH, headH, titleBlock, smallTitle, footerH, signBlock;
    int Mm(double v) const { return (int)(v * dpiY / 25.4 + 0.5); }
};

struct PrintFonts {
    HFONT title, sub, head, cell, cellBold, foot;
    explicit PrintFonts(int dpi) {
        auto mk = [&](double pt, int weight, const wchar_t* face) {
            LOGFONTW lf{};
            lf.lfHeight = -(int)(pt * dpi / 72.0 + 0.5);
            lf.lfWeight = weight;
            lf.lfCharSet = DEFAULT_CHARSET;
            wcscpy_s(lf.lfFaceName, face);
            return CreateFontIndirectW(&lf);
        };
        title = mk(15, FW_SEMIBOLD, L"Segoe UI Semibold");
        sub = mk(9.5, FW_NORMAL, L"Segoe UI");
        head = mk(8.5, FW_SEMIBOLD, L"Segoe UI Semibold");
        cell = mk(9, FW_NORMAL, L"Segoe UI");
        cellBold = mk(9, FW_SEMIBOLD, L"Segoe UI Semibold");
        foot = mk(7.5, FW_NORMAL, L"Segoe UI");
    }
    ~PrintFonts() {
        for (HFONT f : {title, sub, head, cell, cellBold, foot}) DeleteObject(f);
    }
};

Metrics Measure(HDC dc, const PrintDoc& doc) {
    Metrics m{};
    m.dpiY = GetDeviceCaps(dc, LOGPIXELSY);
    m.pageW = GetDeviceCaps(dc, HORZRES);
    m.pageH = GetDeviceCaps(dc, VERTRES);
    m.left = m.Mm(15);
    m.right = m.pageW - m.Mm(12);
    m.top = m.Mm(12);
    m.bottom = m.pageH - m.Mm(12);
    m.rowH = m.Mm(7);
    m.headH = m.Mm(8);
    m.titleBlock = m.Mm(22);
    m.smallTitle = m.Mm(9);
    m.footerH = m.Mm(8);
    m.signBlock = doc.signatures ? m.Mm(30) : 0;
    return m;
}

// Сколько строк помещается на первой и последующих страницах
void RowsPerPage(const Metrics& m, int& first, int& next) {
    int usable = m.bottom - m.footerH;
    first = std::max(1, (usable - m.top - m.titleBlock - m.headH) / m.rowH);
    next = std::max(1, (usable - m.top - m.smallTitle - m.headH) / m.rowH);
}

int PagesFor(const Metrics& m, int rows) {
    int first, next;
    RowsPerPage(m, first, next);
    int pages = 1;
    if (rows > first) pages += (rows - first + next - 1) / next;
    // если подписи не помещаются на последней странице — ещё одна страница
    if (m.signBlock) {
        int lastRows = rows <= first ? rows : (rows - first) - (pages - 2) * next;
        int used = (pages == 1 ? m.titleBlock : m.smallTitle) + m.headH + lastRows * m.rowH;
        if (m.top + used + m.signBlock > m.bottom - m.footerH) pages++;
    }
    return pages;
}

void Text(HDC dc, const std::wstring& s, RECT r, HFONT f, COLORREF c, UINT fmt) {
    SelectObject(dc, f);
    SetTextColor(dc, c);
    DrawTextW(dc, s.c_str(), (int)s.size(), &r, fmt | DT_NOPREFIX | DT_SINGLELINE);
}

void Fill(HDC dc, RECT r, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

COLORREF PrintTone(int tone) {
    switch (tone) {
        case 1: return RGB(21, 128, 61);
        case 2: return RGB(29, 78, 216);
        case 3: return RGB(180, 83, 9);
        case 4: return RGB(185, 28, 28);
    }
    return RGB(17, 24, 39);
}

std::wstring Now() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t b[64];
    swprintf_s(b, L"%02d.%02d.%04d %02d:%02d", t.wDay, t.wMonth, t.wYear, t.wHour, t.wMinute);
    return b;
}

}  // namespace

int CountPages(HDC dc, const PrintDoc& doc) {
    return PagesFor(Measure(dc, doc), (int)doc.rows.size());
}

bool RenderDocument(HDC dc, const PrintDoc& doc, const wchar_t* outputFile) {
    Metrics m = Measure(dc, doc);
    PrintFonts f(m.dpiY);
    const int totalPages = PagesFor(m, (int)doc.rows.size());
    int firstRows, nextRows;
    RowsPerPage(m, firstRows, nextRows);

    // ширины колонок пропорционально экранным
    int sumW = 0;
    for (auto& c : doc.cols) sumW += c.width;
    std::vector<int> colX(doc.cols.size() + 1, m.left);
    for (size_t i = 0; i < doc.cols.size(); i++)
        colX[i + 1] = colX[i] + (int)((double)(m.right - m.left) * doc.cols[i].width / std::max(1, sumW));
    colX.back() = m.right;
    const int pad = m.Mm(1.6);

    DOCINFOW di{sizeof(di)};
    di.lpszDocName = doc.title.c_str();
    di.lpszOutput = outputFile;
    if (StartDocW(dc, &di) <= 0) return false;
    SetBkMode(dc, TRANSPARENT);
    HPEN gridPen = CreatePen(PS_SOLID, std::max(1, m.Mm(0.15)), RGB(209, 213, 219));
    HPEN darkPen = CreatePen(PS_SOLID, std::max(1, m.Mm(0.35)), RGB(55, 65, 81));
    const std::wstring printed = L"Сформировано: " + Now();

    size_t row = 0;
    for (int page = 1; page <= totalPages; page++) {
        StartPage(dc);
        int y = m.top;
        if (page == 1) {
            Text(dc, doc.title, {m.left, y, m.right, y + m.Mm(9)}, f.title, RGB(17, 24, 39), DT_LEFT | DT_VCENTER);
            y += m.Mm(9);
            Text(dc, doc.subtitle, {m.left, y, m.right, y + m.Mm(6)}, f.sub, RGB(75, 85, 99), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            Text(dc, printed, {m.left, y + m.Mm(6), m.right, y + m.Mm(11)}, f.foot, RGB(107, 114, 128), DT_LEFT | DT_VCENTER);
            y = m.top + m.titleBlock;
        } else {
            Text(dc, doc.title + L" (продолжение)", {m.left, y, m.right, y + m.Mm(6)}, f.sub, RGB(75, 85, 99),
                 DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            y = m.top + m.smallTitle;
        }

        // шапка таблицы (не нужна на странице, где остались только подписи)
        bool tableOnPage = page == 1 || row < doc.rows.size();
        if (tableOnPage) Fill(dc, {m.left, y, m.right, y + m.headH}, RGB(238, 242, 255));
        for (size_t c = 0; tableOnPage && c < doc.cols.size(); c++) {
            UINT al = doc.cols[c].fmt == LVCFMT_CENTER ? DT_CENTER : DT_LEFT;
            Text(dc, doc.cols[c].title, {colX[c] + pad, y, colX[c + 1] - pad, y + m.headH}, f.head, RGB(30, 27, 75),
                 al | DT_VCENTER | DT_END_ELLIPSIS);
        }
        if (tableOnPage) {
            SelectObject(dc, darkPen);
            MoveToEx(dc, m.left, y + m.headH, nullptr);
            LineTo(dc, m.right, y + m.headH);
            y += m.headH;
        }

        // строки
        int capacity = page == 1 ? firstRows : nextRows;
        SelectObject(dc, gridPen);
        for (int k = 0; k < capacity && row < doc.rows.size(); k++, row++) {
            const Row& r = doc.rows[row];
            if (row % 2) Fill(dc, {m.left, y, m.right, y + m.rowH}, RGB(248, 249, 252));
            for (size_t c = 0; c < doc.cols.size() && c < r.cells.size(); c++) {
                bool toned = r.tone && std::find(doc.toneCols.begin(), doc.toneCols.end(), (int)c) != doc.toneCols.end();
                UINT al = doc.cols[c].fmt == LVCFMT_CENTER ? DT_CENTER : DT_LEFT;
                Text(dc, r.cells[c], {colX[c] + pad, y, colX[c + 1] - pad, y + m.rowH}, toned ? f.cellBold : f.cell,
                     toned ? PrintTone(r.tone) : RGB(17, 24, 39), al | DT_VCENTER | DT_END_ELLIPSIS);
            }
            SelectObject(dc, gridPen);
            MoveToEx(dc, m.left, y + m.rowH, nullptr);
            LineTo(dc, m.right, y + m.rowH);
            y += m.rowH;
        }
        if (doc.rows.empty() && page == 1) {
            Text(dc, L"Нет данных для печати", {m.left, y, m.right, y + m.rowH * 2}, f.cell, RGB(107, 114, 128),
                 DT_CENTER | DT_VCENTER);
            y += m.rowH * 2;
        }

        // подписи — после последней строки, на последней странице
        if (page == totalPages && doc.signatures) {
            int sy = y + m.Mm(12);  // сразу под таблицей
            const wchar_t* who[2] = {L"Преподаватель", L"Заведующий кафедрой"};
            for (int i = 0; i < 2; i++) {
                int yy = sy + i * m.Mm(11);
                Text(dc, who[i], {m.left, yy, m.left + m.Mm(55), yy + m.Mm(6)}, f.sub, RGB(17, 24, 39), DT_LEFT | DT_BOTTOM);
                SelectObject(dc, darkPen);
                MoveToEx(dc, m.left + m.Mm(58), yy + m.Mm(6), nullptr);
                LineTo(dc, m.left + m.Mm(120), yy + m.Mm(6));
                Text(dc, L"(подпись, ФИО)", {m.left + m.Mm(58), yy + m.Mm(6), m.left + m.Mm(120), yy + m.Mm(10)}, f.foot,
                     RGB(107, 114, 128), DT_CENTER | DT_TOP);
            }
        }

        // нижний колонтитул
        int fy = m.bottom - m.footerH + m.Mm(3);
        Text(dc, L"Учёт успеваемости студентов", {m.left, fy, m.right, m.bottom}, f.foot, RGB(107, 114, 128), DT_LEFT | DT_BOTTOM);
        Text(dc, L"Страница " + std::to_wstring(page) + L" из " + std::to_wstring(totalPages), {m.left, fy, m.right, m.bottom},
             f.foot, RGB(107, 114, 128), DT_RIGHT | DT_BOTTOM);
        EndPage(dc);
    }
    EndDoc(dc);
    DeleteObject(gridPen);
    DeleteObject(darkPen);
    return true;
}

bool PrintDocument(HWND owner, const PrintDoc& doc) {
    // Сначала получаем настройки принтера по умолчанию, чтобы для широких
    // таблиц заранее выбрать альбомную ориентацию
    PRINTDLGW pd{sizeof(pd)};
    pd.hwndOwner = owner;
    pd.Flags = PD_RETURNDEFAULT;
    if (!PrintDlgW(&pd)) {
        MessageBoxW(owner, L"В системе не найден ни один принтер.\nУстановите принтер или «Microsoft Print to PDF».",
                    L"Печать", MB_OK | MB_ICONWARNING);
        return false;
    }
    if (pd.hDevMode && doc.cols.size() > 6) {
        if (auto* dm = (DEVMODEW*)GlobalLock(pd.hDevMode)) {
            dm->dmFields |= DM_ORIENTATION;
            dm->dmOrientation = DMORIENT_LANDSCAPE;
            GlobalUnlock(pd.hDevMode);
        }
    }
    pd.Flags = PD_RETURNDC | PD_NOPAGENUMS | PD_NOSELECTION | PD_USEDEVMODECOPIESANDCOLLATE;
    bool ok = false;
    if (PrintDlgW(&pd) && pd.hDC) {
        HCURSOR old = SetCursor(LoadCursor(nullptr, IDC_WAIT));
        ok = RenderDocument(pd.hDC, doc, nullptr);
        SetCursor(old);
        DeleteDC(pd.hDC);
        if (!ok) MessageBoxW(owner, L"Не удалось выполнить печать.", L"Печать", MB_OK | MB_ICONERROR);
    }
    if (pd.hDevMode) GlobalFree(pd.hDevMode);
    if (pd.hDevNames) GlobalFree(pd.hDevNames);
    return ok;
}
