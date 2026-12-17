// views.cpp — боковое меню, главная панель (дашборд), карточка студента, экспорт CSV
#include "views.h"
#include "print.h"
#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>
#include <fstream>

static const wchar_t* kSidebarClass = L"SgSidebar";
static const wchar_t* kDashClass = L"SgDashboard";
static const wchar_t* kCardClass = L"SgStudentCard";

// ======================================================= Боковое меню ======
struct NavItem { wchar_t icon; const wchar_t* text; };
static const NavItem kNav[kNavCount] = {
    {0xE80F, L"Главная"},        // Home
    {0xE716, L"Студенты"},       // People
    {0xE8F1, L"Дисциплины"},     // Library
    {0xE8FD, L"Журнал оценок"},  // BulletedList
    {0xE9D2, L"Отчёты"},         // AreaChart
};

struct SidebarState { int sel = 0, hot = -1; bool teacher = true; };

// Нижние пункты меню (номера после разделов)
enum { NAV_ABOUT = kNavCount, NAV_USER, NAV_PASSWORD, NAV_TOTAL };
static const NavItem kBottom[3] = {{0xE946, L"О программе"}, {0xE748, L"Сменить пользователя"}, {0xE72E, L"Сменить пароль"}};

static RECT NavRect(HWND h, int i) {
    RECT rc; GetClientRect(h, &rc);
    if (i < kNavCount) return {S(14), S(126) + i * S(50), rc.right - S(14), S(126) + i * S(50) + S(44)};
    int k = i - kNavCount;  // 0 — «О программе» (самый нижний), выше остальные
    int bottom = rc.bottom - S(46) - k * S(48);
    return {S(14), bottom - S(44), rc.right - S(14), bottom};
}

static bool NavVisible(SidebarState* st, int i) { return i != NAV_PASSWORD || st->teacher; }

static int NavHit(HWND h, POINT pt) {
    auto* st = (SidebarState*)GetWindowLongPtrW(h, GWLP_USERDATA);
    for (int i = 0; i < NAV_TOTAL; i++) {
        RECT r = NavRect(h, i);
        if (NavVisible(st, i) && PtInRect(&r, pt)) return i;
    }
    return -1;
}

static void PaintNavItem(HDC dc, RECT r, wchar_t icon, const wchar_t* text, bool sel, bool hot) {
    if (sel) FillRoundRect(dc, r, S(10), RGB(255, 255, 255), CLR_NONE, 36);
    else if (hot) FillRoundRect(dc, r, S(10), RGB(255, 255, 255), CLR_NONE, 18);
    if (sel) {
        RECT bar{r.left, r.top + S(10), r.left + S(4), r.bottom - S(10)};
        FillRoundRect(dc, bar, S(2), RGB(165, 180, 252));
    }
    COLORREF fg = sel ? RGB(255, 255, 255) : RGB(199, 210, 254);
    DrawTextIn(dc, std::wstring(1, icon), {r.left + S(18), r.top, r.left + S(44), r.bottom}, g_fonts.icon, fg,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextIn(dc, text, {r.left + S(50), r.top, r.right - S(8), r.bottom}, sel ? g_fonts.bold : g_fonts.normal, fg);
}

static LRESULT CALLBACK SidebarProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto* st = (SidebarState*)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (m) {
        case WM_NCCREATE:
            SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR) new SidebarState());
            break;
        case WM_NCDESTROY:
            delete st;
            break;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PaintBuffer pb(h);
            {
                Gdiplus::Graphics g(pb.dc);
                Gdiplus::LinearGradientBrush br(Gdiplus::Point(0, 0), Gdiplus::Point(0, pb.rc.bottom + 1),
                                                Gdiplus::Color(255, 30, 27, 75), Gdiplus::Color(255, 55, 48, 140));
                g.FillRectangle(&br, 0, 0, pb.rc.right, pb.rc.bottom);
            }
            // логотип
            RECT logo{S(22), S(30), S(22) + S(46), S(30) + S(46)};
            FillRoundRect(pb.dc, logo, S(12), RGB(99, 102, 241));
            DrawTextIn(pb.dc, std::wstring(1, (wchar_t)0xE7BE), logo, g_fonts.iconLarge, RGB(255, 255, 255),
                       DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            DrawTextIn(pb.dc, L"Успеваемость", {S(80), S(28), pb.rc.right - S(8), S(54)}, g_fonts.h2, RGB(255, 255, 255));
            DrawTextIn(pb.dc, L"учёт студентов", {S(80), S(54), pb.rc.right - S(8), S(76)}, g_fonts.note, RGB(165, 180, 252));
            DrawTextIn(pb.dc, L"МЕНЮ", {S(30), S(100), pb.rc.right, S(120)}, g_fonts.smallBold, RGB(129, 140, 248));

            for (int i = 0; i < kNavCount; i++)
                PaintNavItem(pb.dc, NavRect(h, i), kNav[i].icon, kNav[i].text, st->sel == i, st->hot == i);
            for (int i = NAV_ABOUT; i < NAV_TOTAL; i++)
                if (NavVisible(st, i))
                    PaintNavItem(pb.dc, NavRect(h, i), kBottom[i - NAV_ABOUT].icon, kBottom[i - NAV_ABOUT].text, false,
                                 st->hot == i);
            // текущая роль
            int ry = pb.rc.bottom - S(30);
            FillCircle(pb.dc, S(34), ry, S(4), st->teacher ? RGB(74, 222, 128) : RGB(251, 191, 36));
            DrawTextIn(pb.dc, st->teacher ? L"Преподаватель" : L"Режим просмотра", {S(46), ry - S(11), pb.rc.right, ry + S(11)},
                       g_fonts.note, RGB(199, 210, 254));
            DrawTextIn(pb.dc, L"v1.0", {S(46), ry - S(11), pb.rc.right - S(24), ry + S(11)}, g_fonts.note,
                       RGB(129, 140, 248), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            return 0;
        }
        case WM_MOUSEMOVE: {
            int hot = NavHit(h, {GET_X_LPARAM(l), GET_Y_LPARAM(l)});
            if (hot != st->hot) {
                st->hot = hot;
                InvalidateRect(h, nullptr, FALSE);
                TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0};
                TrackMouseEvent(&t);
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            st->hot = -1;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_SETCURSOR:
            if (st->hot >= 0) { SetCursor(LoadCursor(nullptr, IDC_HAND)); return TRUE; }
            break;
        case WM_LBUTTONDOWN: {
            int i = NavHit(h, {GET_X_LPARAM(l), GET_Y_LPARAM(l)});
            if (i >= 0 && i < kNavCount) SendMessageW(GetParent(h), WM_COMMAND, IDC_NAV_BASE + i, 0);
            else if (i == NAV_ABOUT) SendMessageW(GetParent(h), WM_COMMAND, IDC_NAV_ABOUT, 0);
            else if (i == NAV_USER) SendMessageW(GetParent(h), WM_COMMAND, IDC_NAV_USER, 0);
            else if (i == NAV_PASSWORD) SendMessageW(GetParent(h), WM_COMMAND, IDC_NAV_PASSWORD, 0);
            return 0;
        }
        case WM_SIZE:
            InvalidateRect(h, nullptr, FALSE);
            return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

HWND CreateSidebar(HWND parent) {
    return CreateWindowExW(0, kSidebarClass, L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, parent, nullptr, g_hInst, nullptr);
}

void Sidebar_SetRole(HWND sidebar, bool teacher) {
    auto* st = (SidebarState*)GetWindowLongPtrW(sidebar, GWLP_USERDATA);
    st->teacher = teacher;
    InvalidateRect(sidebar, nullptr, FALSE);
}

void Sidebar_SetSelection(HWND sidebar, int index) {
    auto* st = (SidebarState*)GetWindowLongPtrW(sidebar, GWLP_USERDATA);
    st->sel = index;
    InvalidateRect(sidebar, nullptr, FALSE);
}

// ======================================================= Главная панель =====
static void StatCard(HDC dc, RECT r, wchar_t icon, COLORREF color, const std::wstring& value, const std::wstring& label) {
    FillRoundRect(dc, r, S(14), Theme::Card, Theme::Border);
    int cy = (r.top + r.bottom) / 2, rad = S(26), cx = r.left + S(22) + rad;
    FillCircle(dc, cx, cy, rad, Mix(color, RGB(255, 255, 255), 0.86));
    DrawTextIn(dc, std::wstring(1, icon), {cx - rad, cy - rad, cx + rad, cy + rad}, g_fonts.iconLarge, color,
               DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    DrawTextIn(dc, value, {r.left + S(92), r.top + S(10), r.right - S(12), cy + S(10)}, g_fonts.big, Theme::Text,
               DT_LEFT | DT_BOTTOM | DT_SINGLELINE);
    DrawTextIn(dc, label, {r.left + S(92), cy + S(10), r.right - S(12), r.bottom - S(8)}, g_fonts.note, Theme::Muted,
               DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void HLine(HDC dc, int x0, int x1, int y, COLORREF c) {
    RECT r{x0, y, x1, y + 1};
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

static void PaintDashboard(HWND h) {
    PaintBuffer pb(h);
    HBRUSH bg = CreateSolidBrush(Theme::Bg);
    FillRect(pb.dc, &pb.rc, bg);
    DeleteObject(bg);
    const int W = pb.rc.right, H = pb.rc.bottom, gap = S(20);

    // --- расчёт показателей
    struct Ranked { const Student* s; StudentStats st; };
    std::vector<Ranked> ranked;
    double gpaSum = 0;
    int debtors = 0;
    for (auto& s : g_db.students) {
        StudentStats st = g_db.CalcStudent(s.id);
        if (st.debts) debtors++;
        if (st.gradeCount) { ranked.push_back({&s, st}); gpaSum += st.gpa; }
    }
    std::sort(ranked.begin(), ranked.end(), [](const Ranked& a, const Ranked& b) {
        return a.st.gpa != b.st.gpa ? a.st.gpa > b.st.gpa : a.st.avg > b.st.avg;
    });

    // --- карточки показателей
    int cw = (W - 3 * gap) / 4, ch = S(108);
    RECT c1{0, 0, cw, ch};
    StatCard(pb.dc, c1, 0xE716, Theme::Accent, std::to_wstring(g_db.students.size()), L"Студентов в базе");
    OffsetRect(&c1, cw + gap, 0);
    StatCard(pb.dc, c1, 0xE8F1, RGB(2, 132, 199), std::to_wstring(g_db.subjects.size()), L"Учебных дисциплин");
    OffsetRect(&c1, cw + gap, 0);
    StatCard(pb.dc, c1, 0xE734, Theme::Good, ranked.empty() ? L"—" : Fmt2(gpaSum / ranked.size()), L"Средний GPA студентов");
    OffsetRect(&c1, cw + gap, 0);
    c1.right = W;
    StatCard(pb.dc, c1, 0xE7BA, Theme::Bad, std::to_wstring(debtors), L"С задолженностями");

    // --- диаграмма распределения оценок
    int top = ch + gap;
    int leftW = (W - gap) * 58 / 100;
    RECT cr{0, top, leftW, H};
    FillRoundRect(pb.dc, cr, S(14), Theme::Card, Theme::Border);
    DrawTextIn(pb.dc, L"Распределение оценок", {cr.left + S(24), cr.top + S(18), cr.right - S(24), cr.top + S(46)},
               g_fonts.h2, Theme::Text);
    DrawTextIn(pb.dc, L"Буквенная шкала кредитной системы · всего оценок: " + std::to_wstring(g_db.grades.size()),
               {cr.left + S(24), cr.top + S(46), cr.right - S(24), cr.top + S(68)}, g_fonts.note, Theme::Muted);

    static const wchar_t* letters[11] = {L"A", L"A-", L"B+", L"B", L"B-", L"C+", L"C", L"C-", L"D+", L"D", L"F"};
    static const int tones[11] = {1, 1, 2, 2, 2, 3, 3, 3, 3, 3, 4};
    int counts[11] = {};
    for (auto& g : g_db.grades) {
        const wchar_t* L = LetterFor(g.points).letter;
        for (int i = 0; i < 11; i++)
            if (wcscmp(L, letters[i]) == 0) { counts[i]++; break; }
    }
    int maxc = 1;
    for (int c : counts) maxc = std::max(maxc, c);
    // «красивый» шаг шкалы: 1, 2, 5, 10, 20, 25, 50 ...
    int step = 1;
    for (int s : {1, 2, 5, 10, 20, 25, 50, 100, 200, 250, 500, 1000})
        if (s * 4 >= maxc) { step = s; break; } else step = s;
    while (step * 4 < maxc) step *= 2;
    int ymax = step * 4;

    int px0 = cr.left + S(56), px1 = cr.right - S(24), py0 = cr.top + S(96), py1 = cr.bottom - S(46);
    if (py1 > py0 + S(40)) {
        for (int k = 0; k <= 4; k++) {
            int y = py1 - (py1 - py0) * k / 4;
            HLine(pb.dc, px0, px1, y, k == 0 ? RGB(209, 213, 219) : RGB(238, 240, 244));
            DrawTextIn(pb.dc, std::to_wstring(step * k), {cr.left + S(10), y - S(10), px0 - S(10), y + S(10)},
                       g_fonts.note, Theme::Muted, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
        double slot = (px1 - px0) / 11.0;
        int bw = std::max(4, (int)(slot * 0.56));
        for (int i = 0; i < 11; i++) {
            int x = px0 + (int)(slot * i + (slot - bw) / 2);
            int bh = (int)((double)(py1 - py0) * counts[i] / ymax);
            COLORREF col = ToneColor(tones[i]);
            if (bh > 0) {
                RECT bar{x, py1 - bh, x + bw, py1 + 1};
                FillRoundRect(pb.dc, bar, std::min(S(6), bw / 2), Mix(col, RGB(255, 255, 255), 0.12));
            }
            DrawTextIn(pb.dc, std::to_wstring(counts[i]), {x - S(10), py1 - bh - S(24), x + bw + S(10), py1 - bh - S(4)},
                       g_fonts.smallBold, Theme::Text, DT_CENTER | DT_BOTTOM | DT_SINGLELINE);
            DrawTextIn(pb.dc, letters[i], {x - S(10), py1 + S(8), x + bw + S(10), py1 + S(30)}, g_fonts.smallBold, col,
                       DT_CENTER | DT_TOP | DT_SINGLELINE);
        }
    }

    // --- рейтинг лучших студентов
    RECT rr{leftW + gap, top, W, H};
    FillRoundRect(pb.dc, rr, S(14), Theme::Card, Theme::Border);
    DrawTextIn(pb.dc, L"Лучшие студенты", {rr.left + S(24), rr.top + S(18), rr.right - S(24), rr.top + S(46)},
               g_fonts.h2, Theme::Text);
    DrawTextIn(pb.dc, L"Рейтинг по GPA с учётом кредитов", {rr.left + S(24), rr.top + S(46), rr.right - S(24), rr.top + S(68)},
               g_fonts.note, Theme::Muted);
    int y = rr.top + S(82), rowH = S(56);
    if (ranked.empty())
        DrawTextIn(pb.dc, L"Пока нет оценок", {rr.left + S(24), y, rr.right - S(24), y + rowH}, g_fonts.normal, Theme::Muted);
    const COLORREF medals[3] = {RGB(234, 179, 8), RGB(148, 163, 184), RGB(205, 127, 50)};
    for (int i = 0; i < (int)ranked.size() && y + rowH <= rr.bottom - S(10); i++, y += rowH) {
        auto& r = ranked[i];
        int cx = rr.left + S(24) + S(18), cy = y + rowH / 2;
        bool medal = i < 3;
        FillCircle(pb.dc, cx, cy, S(18), medal ? medals[i] : Theme::AccentSoft);
        DrawTextIn(pb.dc, std::to_wstring(i + 1), {cx - S(18), cy - S(18), cx + S(18), cy + S(18)}, g_fonts.bold,
                   medal ? RGB(255, 255, 255) : Theme::Accent, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DrawTextIn(pb.dc, r.s->fio, {rr.left + S(74), y + S(8), rr.right - S(96), y + S(30)}, g_fonts.bold, Theme::Text);
        DrawTextIn(pb.dc, L"Группа " + r.s->group + L"  ·  средний балл " + Fmt1(r.st.avg),
                   {rr.left + S(74), y + S(30), rr.right - S(96), y + S(50)}, g_fonts.note, Theme::Muted);
        DrawTextIn(pb.dc, Fmt2(r.st.gpa), {rr.right - S(96), y + S(6), rr.right - S(24), y + S(32)}, g_fonts.h2,
                   Theme::Accent, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        DrawTextIn(pb.dc, L"GPA", {rr.right - S(96), y + S(30), rr.right - S(24), y + S(50)}, g_fonts.note, Theme::Muted,
                   DT_RIGHT | DT_TOP | DT_SINGLELINE);
        if (i + 1 < (int)ranked.size() && y + 2 * rowH <= rr.bottom - S(10))
            HLine(pb.dc, rr.left + S(24), rr.right - S(24), y + rowH, RGB(241, 243, 247));
    }
}

static LRESULT CALLBACK DashProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: PaintDashboard(h); return 0;
        case WM_SIZE: InvalidateRect(h, nullptr, FALSE); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

HWND CreateDashboard(HWND parent) {
    return CreateWindowExW(0, kDashClass, L"", WS_CHILD, 0, 0, 0, 0, parent, nullptr, g_hInst, nullptr);
}

// ======================================================= Экспорт в CSV =====
static std::wstring CsvCell(std::wstring s) {
    // числа записываем с десятичной запятой — так их понимает русский Excel
    wchar_t* end = nullptr;
    if (!s.empty()) {
        wcstod(s.c_str(), &end);
        if (end && *end == 0)
            for (auto& c : s) if (c == L'.') c = L',';
    }
    if (s.find_first_of(L";\"\n") != std::wstring::npos) {
        std::wstring q = L"\"";
        for (wchar_t c : s) { if (c == L'"') q += L'"'; q += c; }
        return q + L"\"";
    }
    return s;
}

bool ExportTableCsv(HWND owner, const Table& table, const std::wstring& defaultName) {
    wchar_t file[MAX_PATH];
    wcscpy_s(file, defaultName.c_str());
    OPENFILENAMEW ofn{sizeof(ofn)};
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"Таблица CSV для Excel (*.csv)\0*.csv\0Все файлы (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"csv";
    ofn.lpstrTitle = L"Экспорт таблицы";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&ofn)) return false;

    std::wstring text;
    const auto& cols = table.Columns();
    for (size_t i = 0; i < cols.size(); i++) text += (i ? L";" : L"") + CsvCell(cols[i].title);
    text += L"\r\n";
    for (auto& r : table.Rows()) {
        for (size_t i = 0; i < r.cells.size(); i++) text += (i ? L";" : L"") + CsvCell(r.cells[i]);
        text += L"\r\n";
    }
    int n = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0, nullptr, nullptr);
    std::string utf8(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), &utf8[0], n, nullptr, nullptr);

    std::ofstream f(file, std::ios::binary | std::ios::trunc);
    if (f) {
        f.write("\xEF\xBB\xBF", 3);  // BOM, чтобы Excel распознал UTF-8
        f.write(utf8.data(), (std::streamsize)utf8.size());
    }
    if (!f) {
        MessageBoxW(owner, L"Не удалось сохранить файл. Возможно, он открыт в другой программе.", L"Ошибка",
                    MB_OK | MB_ICONERROR);
        return false;
    }
    std::wstring msg = std::wstring(L"Файл сохранён:\n") + file + L"\n\nОткрыть его сейчас?";
    if (MessageBoxW(owner, msg.c_str(), L"Экспорт завершён", MB_YESNO | MB_ICONINFORMATION) == IDYES)
        ShellExecuteW(owner, L"open", file, nullptr, nullptr, SW_SHOWNORMAL);
    return true;
}

// ===================================================== Карточка студента ===
struct CardState {
    int studentId = 0;
    Table table;
    HWND btnClose = nullptr, btnExport = nullptr, btnPrint = nullptr;
    bool done = false;
};

static void CardLayout(HWND h, CardState* st) {
    RECT rc; GetClientRect(h, &rc);
    st->table.Move({S(32), S(268), rc.right - S(32), rc.bottom - S(92)});
    MoveWindow(st->btnClose, rc.right - S(24) - S(140), rc.bottom - S(62), S(140), S(40), TRUE);
    MoveWindow(st->btnPrint, rc.right - S(24) - S(140) - S(12) - S(130), rc.bottom - S(62), S(130), S(40), TRUE);
    MoveWindow(st->btnExport, rc.right - S(24) - S(140) - S(130) - S(24) - S(200), rc.bottom - S(62), S(200), S(40), TRUE);
}

static void PaintCard(HWND h, CardState* st) {
    PaintBuffer pb(h);
    HBRUSH bg = CreateSolidBrush(Theme::Bg);
    FillRect(pb.dc, &pb.rc, bg);
    DeleteObject(bg);
    const Student* s = g_db.FindStudent(st->studentId);
    if (!s) return;
    StudentStats ss = g_db.CalcStudent(s->id);
    const int W = pb.rc.right;

    // шапка
    RECT head{S(24), S(24), W - S(24), S(24) + S(104)};
    FillRoundRect(pb.dc, head, S(14), Theme::Card, Theme::Border);
    int ax = head.left + S(24) + S(32), ay = (head.top + head.bottom) / 2;
    FillCircle(pb.dc, ax, ay, S(32), Theme::Accent);
    std::wstring initials;
    for (size_t i = 0; i < s->fio.size() && initials.size() < 2; i++)
        if (i == 0 || s->fio[i - 1] == L' ') initials += s->fio[i];
    DrawTextIn(pb.dc, initials, {ax - S(32), ay - S(32), ax + S(32), ay + S(32)}, g_fonts.h2, RGB(255, 255, 255),
               DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    DrawTextIn(pb.dc, s->fio, {head.left + S(112), head.top + S(16), head.right - S(24), head.top + S(56)}, g_fonts.title,
               Theme::Text);
    std::wstring info = L"Группа " + s->group + L"   ·   " + std::to_wstring(s->course) + L" курс   ·   Зачётная книжка № " +
                        (s->recordBook.empty() ? L"—" : s->recordBook);
    DrawTextIn(pb.dc, info, {head.left + S(112), head.top + S(58), head.right - S(24), head.top + S(84)}, g_fonts.normal,
               Theme::Muted);

    // показатели
    int tone = 0;
    std::wstring status = StatusOf(ss, &tone);
    struct Chip { const wchar_t* label; std::wstring value; COLORREF color; };
    Chip chips[4] = {
        {L"Средний балл", ss.gradeCount ? Fmt1(ss.avg) : L"—", Theme::Text},
        {L"GPA", ss.gradeCount ? Fmt2(ss.gpa) : L"—", Theme::Accent},
        {L"Задолженности", std::to_wstring(ss.debts), ss.debts ? Theme::Bad : Theme::Good},
        {L"Статус", status, tone ? ToneColor(tone) : Theme::Muted},
    };
    int gap = S(16), cw = (W - S(48) - 3 * gap) / 4, y0 = S(144);
    for (int i = 0; i < 4; i++) {
        RECT r{S(24) + i * (cw + gap), y0, S(24) + i * (cw + gap) + cw, y0 + S(88)};
        if (i == 3) r.right = W - S(24);
        FillRoundRect(pb.dc, r, S(12), Theme::Card, Theme::Border);
        DrawTextIn(pb.dc, chips[i].label, {r.left + S(18), r.top + S(14), r.right - S(12), r.top + S(36)}, g_fonts.note,
                   Theme::Muted);
        DrawTextIn(pb.dc, chips[i].value, {r.left + S(18), r.top + S(38), r.right - S(12), r.bottom - S(12)},
                   i == 3 ? g_fonts.h2 : g_fonts.big, chips[i].color);
    }

    // подложка таблицы
    RECT tc{S(24), S(252), W - S(24), pb.rc.bottom - S(84)};
    FillRoundRect(pb.dc, tc, S(14), Theme::Card, Theme::Border);

    // пояснение к формуле
    DrawTextIn(pb.dc, L"РД — рейтинг допуска (среднее текущего контроля)\nИтог = РД × 0,6 + Экзамен × 0,4",
               {S(28), pb.rc.bottom - S(62), W - S(560), pb.rc.bottom - S(16)}, g_fonts.note, Theme::Muted,
               DT_LEFT | DT_TOP | DT_WORDBREAK);
}

static void FillCardTable(CardState* st) {
    std::vector<Row> rows;
    for (auto& r : g_db.StudentResults(st->studentId)) {
        const Subject* sub = g_db.FindSubject(r.subjectId);
        if (!sub) continue;
        LetterInfo li = LetterFor(r.score);
        auto part = [&](int i) { return r.byType[i] >= 0 ? std::to_wstring(r.byType[i]) : std::wstring(L"—"); };
        std::wstring result = li.trad;
        int tone = li.tone;
        if (!r.isFinal) {
            bool noAdmission = r.rd >= 0 && !r.Admitted();
            result = noAdmission ? L"Нет допуска" : L"Ожидает экзамена";
            tone = noAdmission ? TONE_BAD : TONE_NONE;
        }
        rows.push_back({r.subjectId,
                        {sub->name, std::to_wstring(sub->credits), part(0), part(1), r.rd >= 0 ? Fmt1(r.rd) : L"—", part(2),
                         Fmt1(r.score), li.letter, Fmt2(li.gp), result},
                        tone});
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.cells[0] < b.cells[0]; });
    st->table.SetRows(std::move(rows));
}

static LRESULT CALLBACK CardProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto* st = (CardState*)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (m) {
        case WM_NCCREATE:
            SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)l)->lpCreateParams);
            break;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: PaintCard(h, st); return 0;
        case WM_SIZE:
            CardLayout(h, st);
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_GETMINMAXINFO:
            ((MINMAXINFO*)l)->ptMinTrackSize = {S(760), S(560)};
            return 0;
        case WM_NOTIFY: {
            LRESULT res = 0;
            if (st && st->table.HandleNotify((NMHDR*)l, res)) return res;
            break;
        }
        case WM_COMMAND:
            if (LOWORD(w) == IDCANCEL || LOWORD(w) == IDOK) { st->done = true; return 0; }
            if (LOWORD(w) == 10) {
                const Student* s = g_db.FindStudent(st->studentId);
                ExportTableCsv(h, st->table, L"Ведомость - " + (s ? s->fio : L"") + L".csv");
                return 0;
            }
            if (LOWORD(w) == 11) {
                const Student* s = g_db.FindStudent(st->studentId);
                if (!s) return 0;
                StudentStats ss = g_db.CalcStudent(s->id);
                PrintDoc doc;
                doc.title = L"Карточка успеваемости: " + s->fio;
                doc.subtitle = L"Группа " + s->group + L" · " + std::to_wstring(s->course) + L" курс · зачётная книжка № " +
                               (s->recordBook.empty() ? L"—" : s->recordBook) + L" · средний балл " +
                               (ss.gradeCount ? Fmt1(ss.avg) : L"—") + L" · GPA " + (ss.gradeCount ? Fmt2(ss.gpa) : L"—");
                doc.cols = st->table.Columns();
                doc.rows = st->table.Rows();
                doc.toneCols = st->table.toneCols;
                PrintDocument(h, doc);
                return 0;
            }
            return 0;
        case WM_CLOSE:
            st->done = true;
            return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

void ShowStudentCard(HWND owner, int studentId) {
    const Student* s = g_db.FindStudent(studentId);
    if (!s) return;
    CardState st;
    st.studentId = studentId;
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MAXIMIZEBOX | WS_CLIPCHILDREN;
    RECT wr{0, 0, S(960), S(680)};
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    RECT orc; GetWindowRect(owner, &orc);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    HWND h = CreateWindowExW(0, kCardClass, (L"Карточка студента — " + s->fio).c_str(), style,
                             orc.left + (orc.right - orc.left - ww) / 2, orc.top + (orc.bottom - orc.top - wh) / 2, ww, wh,
                             owner, nullptr, g_hInst, &st);
    st.table.Create(h, 100);
    st.table.toneCols = {6, 7, 9};
    st.table.SetColumns({{L"Дисциплина", 210}, {L"Кредиты", 64, LVCFMT_CENTER}, {L"РК 1", 52, LVCFMT_CENTER},
                         {L"РК 2", 52, LVCFMT_CENTER}, {L"РД", 56, LVCFMT_CENTER}, {L"Экзамен", 70, LVCFMT_CENTER},
                         {L"Итог", 60, LVCFMT_CENTER}, {L"Буква", 56, LVCFMT_CENTER}, {L"GPA", 56, LVCFMT_CENTER},
                         {L"Оценка", 150}});
    ShowWindow(st.table.hwnd, SW_SHOW);
    st.btnClose = CreateFlatButton(h, IDCANCEL, L"Закрыть", 0, BTN_PRIMARY, Theme::Bg);
    st.btnExport = CreateFlatButton(h, 10, L"Экспорт в Excel", 0xEDE1, BTN_SECONDARY, Theme::Bg);
    st.btnPrint = CreateFlatButton(h, 11, L"Печать", 0xE749, BTN_SECONDARY, Theme::Bg);
    CardLayout(h, &st);
    FillCardTable(&st);
    RunModalLoop(owner, h, st.done);
}

// ==================================================== Регистрация классов ==
void RegisterViewClasses() {
    WNDCLASSEXW wc{sizeof(wc)};
    wc.hInstance = g_hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);

    wc.lpfnWndProc = SidebarProc;
    wc.lpszClassName = kSidebarClass;
    RegisterClassExW(&wc);

    wc.lpfnWndProc = DashProc;
    wc.lpszClassName = kDashClass;
    RegisterClassExW(&wc);

    wc.lpfnWndProc = CardProc;
    wc.lpszClassName = kCardClass;
    wc.hIcon = MakeAppIcon(32);
    RegisterClassExW(&wc);
}
