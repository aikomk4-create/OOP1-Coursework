// main.cpp — главное окно приложения «Учёт успеваемости студентов»
// Курсовой проект: «Разработка приложения для учета успеваемости студентов»
// Язык: C++17, графический интерфейс: Windows API + GDI+ (без сторонних библиотек)
#include "ui.h"
#include "model.h"
#include "views.h"
#include "print.h"
#include <commdlg.h>
#include <fstream>
#include <sstream>
#include <uxtheme.h>
#include <shellapi.h>
#include <map>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

Database g_db;

// ------------------------------------------------------------ Идентификаторы
enum {
    IDC_SEARCH = 100,
    IDC_TBL_STUD = 200, IDC_TBL_SUBJ, IDC_TBL_GRADE, IDC_TBL_REP,
    IDC_STUD_ADD = 300, IDC_STUD_EDIT, IDC_STUD_DEL, IDC_STUD_CARD, IDC_STUD_GROUP, IDC_STUD_IMPORT,
    IDC_SUBJ_ADD = 320, IDC_SUBJ_EDIT, IDC_SUBJ_DEL,
    IDC_GRADE_ADD = 340, IDC_GRADE_EDIT, IDC_GRADE_DEL, IDC_GRADE_GROUP, IDC_GRADE_SUBJ,
    IDC_REP_TYPE = 360, IDC_REP_GROUP, IDC_REP_EXPORT, IDC_REP_SUBJ, IDC_REP_PRINT,
};
enum Page { PAGE_HOME, PAGE_STUDENTS, PAGE_SUBJECTS, PAGE_GRADES, PAGE_REPORTS };
enum ReportType { REP_RATING, REP_SUBJECTS, REP_DEBTORS, REP_GROUPS, REP_SHEET };
static const wchar_t* kReportNames[5] = {L"Рейтинг студентов", L"Успеваемость по дисциплинам", L"Список задолжников",
                                         L"Сводка по группам", L"Экзаменационная ведомость"};

// ------------------------------------------------------- Состояние окна -----
static std::wstring g_dataPath, g_settingsPath;
static bool g_readOnly = false;  // режим просмотра (студент)
static HWND g_main, g_sidebar, g_dash, g_search;
static int g_page = PAGE_HOME;
static bool g_suppressSearch = false;
static Table g_tStud, g_tSubj, g_tGrade, g_tRep;
static int g_repShown = -1;
static HWND g_cbStudGroup, g_cbGradeGroup, g_cbGradeSubj, g_cbRepType, g_cbRepGroup, g_cbRepSubj;
std::vector<int> g_gradeSubjIds;  // соответствие пунктов фильтров дисциплин и их id
static std::wstring g_footer[5];

struct ToolItem { HWND h; int w; std::wstring label; bool combo; bool write = false; };  // write — только для преподавателя
static std::vector<ToolItem> g_left[5], g_right[5];  // элементы панели инструментов страниц
static std::vector<HWND> g_pageCtrls[5];

struct LayoutRects { RECT search{}, card{}, footer{}; std::vector<std::pair<RECT, std::wstring>> labels; } g_lay;

static const wchar_t* kTitles[5] = {L"Главная", L"Студенты", L"Дисциплины", L"Журнал оценок", L"Отчёты"};
static const wchar_t* kSubtitles[5] = {
    L"", L"Список студентов, учебные группы и показатели успеваемости",
    L"Учебные дисциплины, преподаватели и кредиты",
    L"Оценки за рубежный контроль, экзамены и курсовые по 100-балльной шкале",
    L"Рейтинги, сводные ведомости и экспорт данных в Excel"};
static const wchar_t* kCues[5] = {L"", L"Поиск по ФИО, группе, № зачётки…", L"Поиск дисциплины или преподавателя…",
                                  L"Поиск по студенту, дисциплине, дате…", L"Поиск в отчёте…"};

// ============================================================ Утилиты =======
static void SaveData() {
    if (!g_db.Save(g_dataPath))
        MessageBoxW(g_main, (L"Не удалось сохранить данные в файл:\n" + g_dataPath).c_str(), L"Ошибка", MB_OK | MB_ICONERROR);
}

static bool CanEdit() {
    if (!g_readOnly) return true;
    MessageBoxW(g_main, L"Вы вошли в режиме просмотра.\nИзменять данные может только преподаватель "
                        L"(меню «Сменить пользователя»).",
                L"Только просмотр", MB_OK | MB_ICONINFORMATION);
    return false;
}

// Настройки (положение окна, пароль) хранятся в settings.ini рядом с программой
static int IniInt(const wchar_t* sec, const wchar_t* key, int def) {
    return (int)GetPrivateProfileIntW(sec, key, def, g_settingsPath.c_str());
}
static std::wstring IniStr(const wchar_t* sec, const wchar_t* key, const std::wstring& def) {
    wchar_t buf[256];
    GetPrivateProfileStringW(sec, key, def.c_str(), buf, 256, g_settingsPath.c_str());
    return buf;
}
static void IniSet(const wchar_t* sec, const wchar_t* key, const std::wstring& v) {
    WritePrivateProfileStringW(sec, key, v.c_str(), g_settingsPath.c_str());
}
static std::wstring TeacherHash() { return IniStr(L"Auth", L"TeacherHash", HashPassword(L"admin")); }

static int SelectedSubjectId(HWND cb) {  // id дисциплины из фильтра или -1 («Все дисциплины»)
    extern std::vector<int> g_gradeSubjIds;
    int i = (int)SendMessageW(cb, CB_GETCURSEL, 0, 0);
    return (i > 0 && i - 1 < (int)g_gradeSubjIds.size()) ? g_gradeSubjIds[i - 1] : -1;
}

static std::wstring ComboFilter(HWND cb) {  // текст выбранного пункта; "" — «все»
    int i = (int)SendMessageW(cb, CB_GETCURSEL, 0, 0);
    if (i <= 0) return L"";
    int n = (int)SendMessageW(cb, CB_GETLBTEXTLEN, i, 0);
    std::wstring s(n + 1, L'\0');
    SendMessageW(cb, CB_GETLBTEXT, i, (LPARAM)&s[0]);
    s.resize(n);
    return s;
}

static void FillCombo(HWND cb, const std::vector<std::wstring>& items, const std::wstring& keep) {
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    int sel = 0;
    for (size_t i = 0; i < items.size(); i++) {
        SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)items[i].c_str());
        if (!keep.empty() && items[i] == keep) sel = (int)i;
    }
    SendMessageW(cb, CB_SETCURSEL, sel, 0);
}

static std::vector<Row> ApplySearch(std::vector<Row> rows) {
    std::wstring q = GetText(g_search);
    if (q.empty()) return rows;
    std::vector<Row> out;
    for (auto& r : rows)
        for (auto& c : r.cells)
            if (ContainsCI(c, q)) { out.push_back(std::move(r)); break; }
    return out;
}

static bool LessRu(const std::wstring& a, const std::wstring& b) {
    return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE, a.c_str(), (int)a.size(), b.c_str(),
                           (int)b.size(), nullptr, nullptr, 0) == CSTR_LESS_THAN;
}

static std::vector<const Student*> SortedStudents() {
    std::vector<const Student*> v;
    for (auto& s : g_db.students) v.push_back(&s);
    std::sort(v.begin(), v.end(), [](auto a, auto b) { return LessRu(a->fio, b->fio); });
    return v;
}
static std::vector<const Subject*> SortedSubjects() {
    std::vector<const Subject*> v;
    for (auto& s : g_db.subjects) v.push_back(&s);
    std::sort(v.begin(), v.end(), [](auto a, auto b) { return LessRu(a->name, b->name); });
    return v;
}

// ===================================================== Обновление таблиц ====
static void RefreshStudents() {
    std::wstring grp = ComboFilter(g_cbStudGroup);
    std::vector<Row> rows;
    for (auto* s : SortedStudents()) {
        if (!grp.empty() && s->group != grp) continue;
        StudentStats st = g_db.CalcStudent(s->id);
        int tone = 0;
        std::wstring status = StatusOf(st, &tone);
        bool has = st.gradeCount > 0;
        rows.push_back({s->id,
                        {s->recordBook, s->fio, s->group, std::to_wstring(s->course), std::to_wstring(st.gradeCount),
                         has ? Fmt1(st.avg) : L"—", has ? Fmt2(st.gpa) : L"—", status},
                        tone});
    }
    rows = ApplySearch(std::move(rows));
    g_footer[PAGE_STUDENTS] = L"Показано студентов: " + std::to_wstring(rows.size()) + L" из " +
                              std::to_wstring(g_db.students.size()) + L"   ·   двойной щелчок — карточка студента";
    g_tStud.SetRows(std::move(rows));
}

static void RefreshSubjects() {
    std::vector<Row> rows;
    for (auto* s : SortedSubjects()) {
        SubjectStats st = g_db.CalcSubject(s->id);
        LetterInfo li = LetterFor(st.avg);
        bool has = st.gradeCount > 0;
        rows.push_back({s->id,
                        {s->name, s->teacher, std::to_wstring(s->credits), std::to_wstring(st.studentCount),
                         std::to_wstring(st.gradeCount), has ? Fmt1(st.avg) : L"—", has ? li.letter : L"—",
                         std::to_wstring(st.debtors)},
                        has ? li.tone : 0});
    }
    rows = ApplySearch(std::move(rows));
    g_footer[PAGE_SUBJECTS] = L"Показано дисциплин: " + std::to_wstring(rows.size()) + L" из " +
                              std::to_wstring(g_db.subjects.size()) + L"   ·   двойной щелчок — редактирование";
    g_tSubj.SetRows(std::move(rows));
}

static void RefreshGrades() {
    std::wstring grp = ComboFilter(g_cbGradeGroup);
    int si = (int)SendMessageW(g_cbGradeSubj, CB_GETCURSEL, 0, 0);
    int subjId = (si > 0 && si - 1 < (int)g_gradeSubjIds.size()) ? g_gradeSubjIds[si - 1] : -1;

    std::vector<const Grade*> list;
    for (auto& g : g_db.grades) list.push_back(&g);
    std::sort(list.begin(), list.end(), [](auto a, auto b) { return a->date != b->date ? a->date > b->date : a->id > b->id; });

    std::vector<Row> rows;
    for (auto* g : list) {
        const Student* s = g_db.FindStudent(g->studentId);
        const Subject* sub = g_db.FindSubject(g->subjectId);
        if (!s || !sub) continue;
        if (!grp.empty() && s->group != grp) continue;
        if (subjId >= 0 && g->subjectId != subjId) continue;
        LetterInfo li = LetterFor(g->points);
        rows.push_back({g->id,
                        {DateToRu(g->date), s->fio, s->group, sub->name, g->type, std::to_wstring(g->points), li.letter,
                         li.trad},
                        li.tone});
    }
    rows = ApplySearch(std::move(rows));
    g_footer[PAGE_GRADES] = L"Показано оценок: " + std::to_wstring(rows.size()) + L" из " +
                            std::to_wstring(g_db.grades.size()) + L"   ·   щелчок по заголовку колонки — сортировка";
    g_tGrade.SetRows(std::move(rows));
}

static void RefreshReport() {
    int type = (int)SendMessageW(g_cbRepType, CB_GETCURSEL, 0, 0);
    std::wstring grp = ComboFilter(g_cbRepGroup);
    int subjId = SelectedSubjectId(g_cbRepSubj);
    if (type != g_repShown) {
        g_repShown = type;
        switch (type) {
            case REP_RATING:
                g_tRep.toneCols = {7};
                g_tRep.SetColumns({{L"Место", 64}, {L"ФИО студента", 260}, {L"Группа", 80}, {L"Курс", 56, LVCFMT_CENTER},
                                   {L"Ср. балл", 80, LVCFMT_CENTER}, {L"GPA", 70, LVCFMT_CENTER},
                                   {L"Долгов", 70, LVCFMT_CENTER}, {L"Статус", 170}});
                break;
            case REP_SUBJECTS:
                g_tRep.toneCols = {6};
                g_tRep.SetColumns({{L"Дисциплина", 230}, {L"Преподаватель", 170}, {L"Оценок", 70, LVCFMT_CENTER},
                                   {L"Ср. балл", 80, LVCFMT_CENTER}, {L"Мин.", 60, LVCFMT_CENTER},
                                   {L"Макс.", 60, LVCFMT_CENTER}, {L"Буква", 64, LVCFMT_CENTER},
                                   {L"Задолжников", 100, LVCFMT_CENTER}});
                break;
            case REP_DEBTORS:
                g_tRep.toneCols = {3, 4, 5};
                g_tRep.SetColumns({{L"ФИО студента", 260}, {L"Группа", 80}, {L"Дисциплина", 230},
                                   {L"Итоговый балл", 110, LVCFMT_CENTER}, {L"Буква", 64, LVCFMT_CENTER},
                                   {L"Требуется", 160}});
                break;
            case REP_SHEET:
                g_tRep.toneCols = {7, 8, 9};
                g_tRep.SetColumns({{L"№", 40, LVCFMT_CENTER}, {L"ФИО студента", 250}, {L"№ зачётки", 90},
                                   {L"РК 1", 56, LVCFMT_CENTER}, {L"РК 2", 56, LVCFMT_CENTER}, {L"РД", 60, LVCFMT_CENTER},
                                   {L"Экзамен", 70, LVCFMT_CENTER}, {L"Итог", 60, LVCFMT_CENTER},
                                   {L"Буква", 56, LVCFMT_CENTER}, {L"Оценка", 170}});
                break;
            default:
                g_tRep.toneCols = {2};
                g_tRep.SetColumns({{L"Группа", 110}, {L"Студентов", 90, LVCFMT_CENTER}, {L"Ср. балл", 90, LVCFMT_CENTER},
                                   {L"Средний GPA", 100, LVCFMT_CENTER}, {L"Отличников", 100, LVCFMT_CENTER},
                                   {L"Хорошистов", 100, LVCFMT_CENTER}, {L"С долгами", 100, LVCFMT_CENTER}});
        }
    }

    std::vector<Row> rows;
    if (type == REP_RATING) {
        struct R { const Student* s; StudentStats st; };
        std::vector<R> list;
        for (auto& s : g_db.students)
            if (grp.empty() || s.group == grp) list.push_back({&s, g_db.CalcStudent(s.id)});
        std::sort(list.begin(), list.end(), [](const R& a, const R& b) {
            if ((a.st.gradeCount > 0) != (b.st.gradeCount > 0)) return a.st.gradeCount > 0;
            if (a.st.gpa != b.st.gpa) return a.st.gpa > b.st.gpa;
            return a.st.avg > b.st.avg;
        });
        int place = 0;
        for (auto& r : list) {
            int tone = 0;
            std::wstring status = StatusOf(r.st, &tone);
            bool has = r.st.gradeCount > 0;
            rows.push_back({r.s->id,
                            {has ? std::to_wstring(++place) : L"—", r.s->fio, r.s->group, std::to_wstring(r.s->course),
                             has ? Fmt1(r.st.avg) : L"—", has ? Fmt2(r.st.gpa) : L"—", std::to_wstring(r.st.debts), status},
                            tone});
        }
    } else if (type == REP_SUBJECTS) {
        for (auto* s : SortedSubjects()) {
            if (subjId >= 0 && s->id != subjId) continue;
            SubjectStats st = g_db.CalcSubject(s->id, grp);
            bool has = st.gradeCount > 0;
            LetterInfo li = LetterFor(st.avg);
            rows.push_back({s->id,
                            {s->name, s->teacher, std::to_wstring(st.gradeCount), has ? Fmt1(st.avg) : L"—",
                             has ? std::to_wstring(st.minPoints) : L"—", has ? std::to_wstring(st.maxPoints) : L"—",
                             has ? li.letter : L"—", std::to_wstring(st.debtors)},
                            has ? li.tone : 0});
        }
    } else if (type == REP_DEBTORS) {
        for (auto* s : SortedStudents()) {
            if (!grp.empty() && s->group != grp) continue;
            for (auto& r : g_db.StudentResults(s->id)) {
                if (r.score >= kPassPoints || (subjId >= 0 && r.subjectId != subjId)) continue;
                const Subject* sub = g_db.FindSubject(r.subjectId);
                if (!sub) continue;
                LetterInfo li = LetterFor(r.score);
                rows.push_back({s->id, {s->fio, s->group, sub->name, Fmt1(r.score), li.letter, L"Пересдача"}, TONE_BAD});
            }
        }
    } else if (type == REP_GROUPS) {
        int idx = 0;
        for (auto& g : g_db.Groups()) {
            int count = 0, withGrades = 0, excellent = 0, good = 0, debt = 0;
            double sumAvg = 0, sumGpa = 0;
            for (auto& s : g_db.students) {
                if (s.group != g) continue;
                count++;
                StudentStats st = g_db.CalcStudent(s.id);
                if (!st.gradeCount) continue;
                withGrades++;
                sumAvg += st.avg;
                sumGpa += st.gpa;
                std::wstring status = StatusOf(st, nullptr);
                if (status == L"Отличник") excellent++;
                if (status == L"Хорошист") good++;
                if (st.debts) debt++;
            }
            double avg = withGrades ? sumAvg / withGrades : 0;
            rows.push_back({idx++,
                            {g, std::to_wstring(count), withGrades ? Fmt1(avg) : L"—",
                             withGrades ? Fmt2(sumGpa / withGrades) : L"—", std::to_wstring(excellent),
                             std::to_wstring(good), std::to_wstring(debt)},
                            withGrades ? LetterFor(avg).tone : 0});
        }
    } else if (subjId >= 0) {  // экзаменационная ведомость по дисциплине
        int n = 0;
        for (auto* s : SortedStudents()) {
            if (!grp.empty() && s->group != grp) continue;
            std::vector<const Grade*> list;
            for (auto& g : g_db.grades)
                if (g.studentId == s->id && g.subjectId == subjId) list.push_back(&g);
            std::wstring num = std::to_wstring(++n);
            if (list.empty()) {
                rows.push_back({s->id, {num, s->fio, s->recordBook, L"—", L"—", L"—", L"—", L"—", L"—", L"Нет оценок"}, 0});
                continue;
            }
            SubjectResult r = CalcResult(subjId, list);
            LetterInfo li = LetterFor(r.score);
            auto part = [&](int i) { return r.byType[i] >= 0 ? std::to_wstring(r.byType[i]) : std::wstring(L"—"); };
            std::wstring result = li.trad;
            int tone = li.tone;
            if (!r.isFinal) {
                bool noAdmission = r.rd >= 0 && !r.Admitted();
                result = noAdmission ? L"Нет допуска" : L"Ожидает экзамена";
                tone = noAdmission ? TONE_BAD : TONE_NONE;
            }
            rows.push_back({s->id,
                            {num, s->fio, s->recordBook, part(0), part(1), r.rd >= 0 ? Fmt1(r.rd) : L"—", part(2),
                             Fmt1(r.score), li.letter, result},
                            tone});
        }
    }
    rows = ApplySearch(std::move(rows));
    static const wchar_t* hints[5] = {L"двойной щелчок — карточка студента", L"итоги по каждой дисциплине",
                                      L"дисциплины с итогом ниже 50 баллов", L"сводные показатели по группам",
                                      L"Итог = РД × 0,6 + Экзамен × 0,4"};
    g_footer[PAGE_REPORTS] = L"Строк в отчёте: " + std::to_wstring(rows.size()) + L"   ·   " + hints[std::max(0, type)];
    if (type == REP_SHEET && subjId < 0)
        g_footer[PAGE_REPORTS] = L"Выберите дисциплину в списке выше, чтобы сформировать экзаменационную ведомость";
    g_tRep.SetRows(std::move(rows));
}

static void RefreshPage(int p) {
    switch (p) {
        case PAGE_HOME: InvalidateRect(g_dash, nullptr, FALSE); break;
        case PAGE_STUDENTS: RefreshStudents(); break;
        case PAGE_SUBJECTS: RefreshSubjects(); break;
        case PAGE_GRADES: RefreshGrades(); break;
        case PAGE_REPORTS: RefreshReport(); break;
    }
    RECT f = g_lay.footer;
    InvalidateRect(g_main, &f, FALSE);
}

// Перестроение фильтров (после изменения данных) с сохранением выбора
static void RebuildFilters() {
    std::vector<std::wstring> groups = {L"Все группы"};
    for (auto& g : g_db.Groups()) groups.push_back(g);
    FillCombo(g_cbStudGroup, groups, ComboFilter(g_cbStudGroup));
    FillCombo(g_cbGradeGroup, groups, ComboFilter(g_cbGradeGroup));
    FillCombo(g_cbRepGroup, groups, ComboFilter(g_cbRepGroup));

    int si = (int)SendMessageW(g_cbGradeSubj, CB_GETCURSEL, 0, 0);
    int keepId = (si > 0 && si - 1 < (int)g_gradeSubjIds.size()) ? g_gradeSubjIds[si - 1] : -1;
    std::vector<std::wstring> subj = {L"Все дисциплины"};
    g_gradeSubjIds.clear();
    int sel = 0;
    for (auto* s : SortedSubjects()) {
        subj.push_back(s->name);
        g_gradeSubjIds.push_back(s->id);
        if (s->id == keepId) sel = (int)g_gradeSubjIds.size();
    }
    int repSel = 0, ri = (int)SendMessageW(g_cbRepSubj, CB_GETCURSEL, 0, 0);
    std::wstring repKeep = ComboFilter(g_cbRepSubj);
    FillCombo(g_cbGradeSubj, subj, L"");
    SendMessageW(g_cbGradeSubj, CB_SETCURSEL, sel, 0);
    for (size_t i = 1; i < subj.size(); i++)
        if (ri > 0 && subj[i] == repKeep) repSel = (int)i;
    FillCombo(g_cbRepSubj, subj, L"");
    SendMessageW(g_cbRepSubj, CB_SETCURSEL, repSel, 0);
}

static void DataChanged() {
    SaveData();
    RebuildFilters();
    RefreshStudents();
    RefreshSubjects();
    RefreshGrades();
    RefreshReport();
    InvalidateRect(g_dash, nullptr, FALSE);
    InvalidateRect(g_main, nullptr, FALSE);
}

// ===================================================== Студенты (CRUD) ======
static bool StudentForm(Student& s, bool isNew) {
    std::vector<Field> f = {
        {L"ФИО студента", FK_TEXT, s.fio},
        {L"Номер зачётной книжки", FK_TEXT, s.recordBook},
        {L"Группа (выберите из списка или введите новую)", FK_COMBO_EDIT, s.group, g_db.Groups()},
        {L"Курс", FK_COMBO, L"", {L"1", L"2", L"3", L"4", L"5"}, std::clamp(s.course, 1, 5) - 1},
    };
    int selfId = s.id;
    auto validate = [selfId](std::vector<Field>& f) -> std::wstring {
        if (f[0].value.empty()) return L"Введите ФИО студента.";
        if (f[0].value.find(L' ') == std::wstring::npos) return L"Укажите как минимум фамилию и имя студента.";
        if (f[2].value.empty()) return L"Укажите учебную группу.";
        if (f[3].sel < 0) return L"Выберите курс.";
        if (!f[1].value.empty())
            for (auto& o : g_db.students)
                if (o.id != selfId && o.recordBook == f[1].value)
                    return L"Зачётная книжка № " + f[1].value + L" уже принадлежит студенту:\n" + o.fio;
        return L"";
    };
    if (!RunForm(g_main, isNew ? L"Новый студент" : L"Редактирование студента",
                 isNew ? L"Заполните данные студента и нажмите «Сохранить»" : L"Измените данные и нажмите «Сохранить»",
                 f, validate))
        return false;
    s.fio = f[0].value;
    s.recordBook = f[1].value;
    s.group = f[2].value;
    s.course = f[3].sel + 1;
    return true;
}

static void AddStudent() {
    if (!CanEdit()) return;
    Student s;
    std::wstring grp = ComboFilter(g_cbStudGroup);
    if (!grp.empty()) s.group = grp;
    if (StudentForm(s, true)) { g_db.AddStudent(s); DataChanged(); }
}

static bool RequireSelection(int id, const wchar_t* what) {
    if (id >= 0) return true;
    MessageBoxW(g_main, (std::wstring(L"Сначала выберите ") + what + L" в таблице.").c_str(), L"Ничего не выбрано",
                MB_OK | MB_ICONINFORMATION);
    return false;
}

static void EditStudent() {
    if (!CanEdit()) return;
    int id = g_tStud.SelectedId();
    if (!RequireSelection(id, L"студента")) return;
    Student s = *g_db.FindStudent(id);
    if (StudentForm(s, false)) { *g_db.FindStudent(id) = s; DataChanged(); }
}

static void DeleteStudent() {
    if (!CanEdit()) return;
    int id = g_tStud.SelectedId();
    if (!RequireSelection(id, L"студента")) return;
    const Student* s = g_db.FindStudent(id);
    int n = g_db.CountGradesOfStudent(id);
    std::wstring msg = L"Удалить студента «" + s->fio + L"»?";
    if (n) msg += L"\n\nВместе с ним будут удалены все его оценки (" + std::to_wstring(n) + L" шт.).";
    if (MessageBoxW(g_main, msg.c_str(), L"Подтверждение удаления", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
        g_db.RemoveStudent(id);
        DataChanged();
    }
}

// =================================================== Дисциплины (CRUD) ======
static bool SubjectForm(Subject& s, bool isNew) {
    std::vector<std::wstring> credits;
    for (int i = 1; i <= 10; i++) credits.push_back(std::to_wstring(i));
    std::vector<Field> f = {
        {L"Название дисциплины", FK_TEXT, s.name},
        {L"Преподаватель", FK_TEXT, s.teacher},
        {L"Количество кредитов", FK_COMBO, L"", credits, std::clamp(s.credits, 1, 10) - 1},
    };
    int selfId = s.id;
    auto validate = [selfId](std::vector<Field>& f) -> std::wstring {
        if (f[0].value.empty()) return L"Введите название дисциплины.";
        for (auto& o : g_db.subjects)
            if (o.id != selfId && ContainsCI(o.name, f[0].value) && o.name.size() == f[0].value.size())
                return L"Дисциплина с таким названием уже существует.";
        if (f[2].sel < 0) return L"Выберите количество кредитов.";
        return L"";
    };
    if (!RunForm(g_main, isNew ? L"Новая дисциплина" : L"Редактирование дисциплины",
                 L"Кредиты используются при расчёте GPA студента", f, validate))
        return false;
    s.name = f[0].value;
    s.teacher = f[1].value;
    s.credits = f[2].sel + 1;
    return true;
}

static void AddSubject() {
    if (!CanEdit()) return;
    Subject s;
    if (SubjectForm(s, true)) { g_db.AddSubject(s); DataChanged(); }
}

static void EditSubject() {
    if (!CanEdit()) return;
    int id = g_tSubj.SelectedId();
    if (!RequireSelection(id, L"дисциплину")) return;
    Subject s = *g_db.FindSubject(id);
    if (SubjectForm(s, false)) { *g_db.FindSubject(id) = s; DataChanged(); }
}

static void DeleteSubject() {
    if (!CanEdit()) return;
    int id = g_tSubj.SelectedId();
    if (!RequireSelection(id, L"дисциплину")) return;
    const Subject* s = g_db.FindSubject(id);
    int n = g_db.CountGradesOfSubject(id);
    std::wstring msg = L"Удалить дисциплину «" + s->name + L"»?";
    if (n) msg += L"\n\nБудут удалены все оценки по этой дисциплине (" + std::to_wstring(n) + L" шт.).";
    if (MessageBoxW(g_main, msg.c_str(), L"Подтверждение удаления", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
        g_db.RemoveSubject(id);
        DataChanged();
    }
}

// ======================================================= Оценки (CRUD) ======
static bool GradeForm(Grade& g, bool isNew) {
    if (g_db.students.empty() || g_db.subjects.empty()) {
        MessageBoxW(g_main, L"Чтобы выставить оценку, сначала добавьте хотя бы одного студента и одну дисциплину.",
                    L"Недостаточно данных", MB_OK | MB_ICONINFORMATION);
        return false;
    }
    auto studs = SortedStudents();
    auto subs = SortedSubjects();
    std::vector<std::wstring> so, bo, to;
    int ss = -1, bs = -1, ts = 0;
    for (size_t i = 0; i < studs.size(); i++) {
        so.push_back(studs[i]->fio + L"  —  " + studs[i]->group);
        if (studs[i]->id == g.studentId) ss = (int)i;
    }
    for (size_t i = 0; i < subs.size(); i++) {
        bo.push_back(subs[i]->name);
        if (subs[i]->id == g.subjectId) bs = (int)i;
    }
    for (int i = 0; i < kControlTypeCount; i++) {
        to.push_back(kControlTypes[i]);
        if (g.type == kControlTypes[i]) ts = i;
    }
    std::vector<Field> f = {
        {L"Студент", FK_COMBO, L"", so, ss},
        {L"Дисциплина", FK_COMBO, L"", bo, bs},
        {L"Вид контроля", FK_COMBO, L"", to, ts},
        {L"Дата", FK_DATE, g.date.empty() ? TodayIso() : g.date},
        {L"Баллы (от 0 до 100)", FK_NUMBER, isNew ? L"" : std::to_wstring(g.points)},
    };
    int selfId = g.id;
    auto validate = [&, selfId](std::vector<Field>& f) -> std::wstring {
        if (f[0].sel < 0) return L"Выберите студента.";
        if (f[1].sel < 0) return L"Выберите дисциплину.";
        if (f[2].sel < 0) return L"Выберите вид контроля.";
        if (f[4].value.empty()) return L"Введите количество баллов.";
        int p = _wtoi(f[4].value.c_str());
        if (p < 0 || p > 100) return L"Баллы должны быть в диапазоне от 0 до 100.";
        int sid = studs[f[0].sel]->id, bid = subs[f[1].sel]->id;
        for (auto& o : g_db.grades)
            if (o.id != selfId && o.studentId == sid && o.subjectId == bid && o.type == f[2].value)
                return L"У этого студента уже есть оценка «" + f[2].value + L"» по этой дисциплине (" +
                       std::to_wstring(o.points) + L" б.).\nИзмените существующую запись в журнале.";
        return L"";
    };
    if (!RunForm(g_main, isNew ? L"Выставление оценки" : L"Изменение оценки",
                 L"Буквенная оценка и GPA рассчитываются автоматически", f, validate))
        return false;
    g.studentId = studs[f[0].sel]->id;
    g.subjectId = subs[f[1].sel]->id;
    g.type = f[2].value;
    g.date = f[3].value;
    g.points = _wtoi(f[4].value.c_str());
    return true;
}

static void AddGrade() {
    if (!CanEdit()) return;
    Grade g;
    int si = (int)SendMessageW(g_cbGradeSubj, CB_GETCURSEL, 0, 0);
    if (si > 0 && si - 1 < (int)g_gradeSubjIds.size()) g.subjectId = g_gradeSubjIds[si - 1];
    if (GradeForm(g, true)) { g_db.AddGrade(g); DataChanged(); }
}

static void EditGrade() {
    if (!CanEdit()) return;
    int id = g_tGrade.SelectedId();
    if (!RequireSelection(id, L"оценку")) return;
    Grade g = *g_db.FindGrade(id);
    if (GradeForm(g, false)) { *g_db.FindGrade(id) = g; DataChanged(); }
}

static void DeleteGrade() {
    if (!CanEdit()) return;
    int id = g_tGrade.SelectedId();
    if (!RequireSelection(id, L"оценку")) return;
    const Grade* g = g_db.FindGrade(id);
    const Student* s = g_db.FindStudent(g->studentId);
    const Subject* sub = g_db.FindSubject(g->subjectId);
    std::wstring msg = L"Удалить оценку?\n\n" + (s ? s->fio : L"") + L"\n" + (sub ? sub->name : L"") + L", " + g->type +
                       L": " + std::to_wstring(g->points) + L" б.";
    if (MessageBoxW(g_main, msg.c_str(), L"Подтверждение удаления", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
        g_db.RemoveGrade(id);
        DataChanged();
    }
}

// ====================================================== Прочие действия =====
static void ShowAbout() {
    MessageBoxW(g_main,
                L"Учёт успеваемости студентов  ·  версия 1.0\n\n"
                L"Курсовой проект на тему:\n«Разработка приложения для учета успеваемости студентов»\n\n"
                L"Разработчик: Казиева Айгерим Бауыржановна\n\n"
                L"Язык программирования: C++17\n"
                L"Интерфейс: Windows API, GDI+\n"
                L"Хранение данных: файл data.txt рядом с программой\n"
                L"Итог по дисциплине = РД × 0,6 + Экзамен × 0,4\n\n"
                L"Горячие клавиши:\n"
                L"Ctrl+1…5 — переход по разделам\n"
                L"Ctrl+N — добавить запись\n"
                L"Ctrl+F — поиск\n"
                L"Ctrl+P — печать отчёта\n"
                L"Enter / двойной щелчок — открыть запись\n"
                L"Delete — удалить выбранную запись",
                L"О программе", MB_OK | MB_ICONINFORMATION);
}

// Название отчёта с учётом выбранных фильтров
static std::wstring ReportCaption(bool forFile) {
    int type = std::max(0, (int)SendMessageW(g_cbRepType, CB_GETCURSEL, 0, 0));
    std::wstring grp = ComboFilter(g_cbRepGroup), subj = ComboFilter(g_cbRepSubj);
    std::wstring name = kReportNames[type];
    std::wstring sep = forFile ? L" - " : L" · ";
    if (!subj.empty() && type != REP_GROUPS && type != REP_RATING) name += sep + subj;
    if (!grp.empty() && type != REP_GROUPS) name += sep + L"группа " + grp;
    return name;
}

static void ExportReport() { ExportTableCsv(g_main, g_tRep, ReportCaption(true) + L".csv"); }

static void PrintReport() {
    int type = std::max(0, (int)SendMessageW(g_cbRepType, CB_GETCURSEL, 0, 0));
    if (type == REP_SHEET && SelectedSubjectId(g_cbRepSubj) < 0) {
        MessageBoxW(g_main, L"Выберите дисциплину для экзаменационной ведомости.", L"Печать", MB_OK | MB_ICONINFORMATION);
        return;
    }
    PrintDoc doc;
    doc.title = kReportNames[type];
    std::wstring grp = ComboFilter(g_cbRepGroup), subj = ComboFilter(g_cbRepSubj);
    if (type == REP_SHEET) {
        const Subject* s = g_db.FindSubject(SelectedSubjectId(g_cbRepSubj));
        doc.subtitle = L"Дисциплина: " + subj + (s ? L" (" + std::to_wstring(s->credits) + L" кр.), преподаватель: " + s->teacher : L"") +
                       L"   ·   Группа: " + (grp.empty() ? L"все" : grp);
        doc.signatures = true;
    } else {
        doc.subtitle = ReportCaption(false);
    }
    doc.cols = g_tRep.Columns();
    doc.rows = g_tRep.Rows();
    doc.toneCols = g_tRep.toneCols;
    PrintDocument(g_main, doc);
}

// Импорт списка студентов из CSV-файла (UTF-8 или Windows-1251)
static void ImportStudents() {
    if (!CanEdit()) return;
    wchar_t file[MAX_PATH] = L"";
    OPENFILENAMEW ofn{sizeof(ofn)};
    ofn.hwndOwner = g_main;
    ofn.lpstrFilter = L"Таблица CSV (*.csv;*.txt)\0*.csv;*.txt\0Все файлы (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Импорт студентов: ФИО; Группа; Курс; № зачётки";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&ofn)) return;

    std::ifstream f(file, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    std::string raw = ss.str();
    if (raw.size() >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB) raw = raw.substr(3);
    UINT cp = CP_UTF8;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, raw.data(), (int)raw.size(), nullptr, 0) == 0 && !raw.empty())
        cp = 1251;  // файл сохранён Excel в кодировке Windows
    int n = MultiByteToWideChar(cp, 0, raw.data(), (int)raw.size(), nullptr, 0);
    std::wstring text(n, L'\0');
    if (n) MultiByteToWideChar(cp, 0, raw.data(), (int)raw.size(), &text[0], n);

    std::vector<std::wstring> skipped;
    int added = g_db.ImportStudentsCsv(text, skipped);
    if (added) DataChanged();
    std::wstring msg = L"Добавлено студентов: " + std::to_wstring(added);
    if (!skipped.empty()) {
        msg += L"\nПропущено строк: " + std::to_wstring(skipped.size()) + L"\n";
        for (size_t i = 0; i < skipped.size() && i < 8; i++) msg += L"\n• " + skipped[i];
        if (skipped.size() > 8) msg += L"\n…";
    }
    MessageBoxW(g_main, msg.c_str(), L"Импорт студентов", MB_OK | (added ? MB_ICONINFORMATION : MB_ICONWARNING));
}

static void ShowPage(int p);

// Роль пользователя: преподаватель или режим просмотра
static void SetRole(bool readOnly) {
    g_readOnly = readOnly;
    if (!g_main) return;
    Sidebar_SetRole(g_sidebar, !readOnly);
    SetWindowTextW(g_main, readOnly ? L"Учёт успеваемости студентов — режим просмотра"
                                    : L"Учёт успеваемости студентов — преподаватель");
    ShowPage(g_page);
}

static bool Login(HWND owner) {
    bool defaultPass = TeacherHash() == HashPassword(L"admin");
    std::vector<Field> f = {
        {L"Роль", FK_COMBO, L"", {L"Преподаватель — полный доступ", L"Студент — только просмотр"}, g_readOnly ? 1 : 0},
        {L"Пароль преподавателя (для студента не нужен)", FK_PASSWORD, L""},
    };
    auto validate = [](std::vector<Field>& f) -> std::wstring {
        if (f[0].sel == 0 && HashPassword(f[1].value) != TeacherHash()) return L"Неверный пароль преподавателя.";
        return L"";
    };
    if (!RunForm(owner, L"Вход в систему",
                 defaultPass ? L"Пароль преподавателя по умолчанию — admin" : L"Выберите роль и введите пароль", f,
                 validate, L"Войти"))
        return false;
    SetRole(f[0].sel == 1);
    return true;
}

static void ChangePassword() {
    if (!CanEdit()) return;
    std::vector<Field> f = {
        {L"Текущий пароль", FK_PASSWORD, L""},
        {L"Новый пароль", FK_PASSWORD, L""},
        {L"Повторите новый пароль", FK_PASSWORD, L""},
    };
    auto validate = [](std::vector<Field>& f) -> std::wstring {
        if (HashPassword(f[0].value) != TeacherHash()) return L"Текущий пароль введён неверно.";
        if (f[1].value.size() < 4) return L"Новый пароль должен содержать не менее 4 символов.";
        if (f[1].value != f[2].value) return L"Новые пароли не совпадают.";
        return L"";
    };
    if (!RunForm(g_main, L"Смена пароля", L"Пароль хранится в виде хеша в файле settings.ini", f, validate)) return;
    IniSet(L"Auth", L"TeacherHash", HashPassword(f[1].value));
    MessageBoxW(g_main, L"Пароль преподавателя изменён.", L"Смена пароля", MB_OK | MB_ICONINFORMATION);
}

static void SaveWindowState() {
    WINDOWPLACEMENT wp{sizeof(wp)};
    GetWindowPlacement(g_main, &wp);
    const RECT& r = wp.rcNormalPosition;
    IniSet(L"Window", L"Left", std::to_wstring(r.left));
    IniSet(L"Window", L"Top", std::to_wstring(r.top));
    IniSet(L"Window", L"Width", std::to_wstring(r.right - r.left));
    IniSet(L"Window", L"Height", std::to_wstring(r.bottom - r.top));
    IniSet(L"Window", L"Maximized", wp.showCmd == SW_SHOWMAXIMIZED ? L"1" : L"0");
    IniSet(L"Window", L"Page", std::to_wstring(g_page));
}

// ============================================================ Разметка ======
static void DoLayout() {
    RECT rc;
    GetClientRect(g_main, &rc);
    const int W = rc.right, H = rc.bottom, sw = S(240);
    MoveWindow(g_sidebar, 0, 0, sw, H, TRUE);
    const int cx = sw + S(32), cr = W - S(32);
    g_lay.labels.clear();
    g_lay.search = {cr - S(320), S(30), cr, S(30) + S(42)};
    PlaceBoxedEdit(g_search, g_lay.search, 40);

    const int ty = S(110), th = S(40);
    if (g_page == PAGE_HOME) {
        MoveWindow(g_dash, cx, ty, cr - cx, H - ty - S(28), TRUE);
        g_lay.card = g_lay.footer = RECT{};
        return;
    }
    int x = cx;
    for (auto& b : g_left[g_page]) {
        if (b.write && g_readOnly) continue;
        if (b.combo) {  // у выпадающего списка высота окна включает раскрывающуюся часть
            PlaceCombo(b.h, x, ty, S(b.w), th);
        } else {
            MoveWindow(b.h, x, ty, S(b.w), th, TRUE);
        }
        x += S(b.w) + S(10);
    }
    int rx = cr;
    for (auto it = g_right[g_page].rbegin(); it != g_right[g_page].rend(); ++it) {
        if (it->write && g_readOnly) continue;
        if (it->combo) {
            PlaceCombo(it->h, rx - S(it->w), ty, S(it->w), th);
        } else {
            MoveWindow(it->h, rx - S(it->w), ty, S(it->w), th, TRUE);
        }
        rx -= S(it->w);
        if (!it->label.empty()) {
            int lw = TextWidth(g_fonts.normal, it->label);
            g_lay.labels.push_back({{rx - S(8) - lw, ty, rx - S(8), ty + th}, it->label});
            rx -= lw + S(8);
        }
        rx -= S(20);
    }
    g_lay.card = {cx, ty + th + S(18), cr, H - S(46)};
    g_lay.footer = {cx + S(4), H - S(40), cr, H - S(12)};
    RECT tr{g_lay.card.left + S(8), g_lay.card.top + S(8), g_lay.card.right - S(8), g_lay.card.bottom - S(8)};
    Table* tables[5] = {nullptr, &g_tStud, &g_tSubj, &g_tGrade, &g_tRep};
    tables[g_page]->Move(tr);
}

static void ShowPage(int p) {
    g_page = p;
    Sidebar_SetSelection(g_sidebar, p);
    auto isWrite = [](int page, HWND h) {
        for (auto* list : {&g_left[page], &g_right[page]})
            for (auto& it : *list)
                if (it.h == h) return it.write;
        return false;
    };
    for (int i = 0; i < 5; i++)
        for (HWND h : g_pageCtrls[i])
            ShowWindow(h, i == p && !(g_readOnly && isWrite(i, h)) ? SW_SHOW : SW_HIDE);
    ShowWindow(g_dash, p == PAGE_HOME ? SW_SHOW : SW_HIDE);
    ShowWindow(g_search, p == PAGE_HOME ? SW_HIDE : SW_SHOW);
    g_suppressSearch = true;
    SetWindowTextW(g_search, L"");
    g_suppressSearch = false;
    SendMessageW(g_search, EM_SETCUEBANNER, TRUE, (LPARAM)kCues[p]);
    DoLayout();
    RefreshPage(p);
    InvalidateRect(g_main, nullptr, FALSE);
}

static void PaintMain() {
    PaintBuffer pb(g_main);
    HBRUSH bg = CreateSolidBrush(Theme::Bg);
    FillRect(pb.dc, &pb.rc, bg);
    DeleteObject(bg);
    const int cx = S(240) + S(32);
    int titleRight = g_page == PAGE_HOME ? pb.rc.right - S(32) : g_lay.search.left - S(20);
    DrawTextIn(pb.dc, kTitles[g_page], {cx, S(24), titleRight, S(64)}, g_fonts.title, Theme::Text);

    std::wstring sub = kSubtitles[g_page];
    if (g_page == PAGE_HOME) {
        wchar_t date[64] = L"";
        GetDateFormatEx(L"ru-RU", DATE_LONGDATE, nullptr, nullptr, date, 64, nullptr);
        sub = std::wstring(L"Сводка успеваемости на ") + date;
    }
    DrawTextIn(pb.dc, sub, {cx, S(64), titleRight, S(88)}, g_fonts.normal, Theme::Muted);

    if (g_page != PAGE_HOME) {
        bool focus = GetFocus() == g_search;
        if (focus) {
            RECT ring = g_lay.search;
            InflateRect(&ring, S(3), S(3));
            FillRoundRect(pb.dc, ring, S(13), Theme::AccentSoft);
        }
        FillRoundRect(pb.dc, g_lay.search, S(10), Theme::Card, focus ? Theme::Accent : Theme::Border);
        RECT ic{g_lay.search.left + S(14), g_lay.search.top, g_lay.search.left + S(40), g_lay.search.bottom};
        DrawTextIn(pb.dc, std::wstring(1, (wchar_t)0xE721), ic, g_fonts.icon, Theme::Muted,
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        for (auto& [r, text] : g_lay.labels)
            DrawTextIn(pb.dc, text, r, g_fonts.normal, Theme::Muted, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        FillRoundRect(pb.dc, g_lay.card, S(14), Theme::Card, Theme::Border);
        DrawTextIn(pb.dc, g_footer[g_page], g_lay.footer, g_fonts.note, Theme::Muted);
    }
}

// =========================================================== Создание =======
static HWND AddButton(int page, bool left, int id, const wchar_t* text, wchar_t icon, BtnStyle style, int w,
                      bool write = true) {
    HWND h = CreateFlatButton(g_main, id, text, icon, style, Theme::Bg);
    (left ? g_left : g_right)[page].push_back({h, w, L"", false, write});
    g_pageCtrls[page].push_back(h);
    return h;
}

static HWND AddFilter(int page, int id, const wchar_t* label, int w) {
    HWND h = CreateCombo(g_main, id);
    g_right[page].push_back({h, w, label, true});
    g_pageCtrls[page].push_back(h);
    return h;
}

static void CreateTable(Table& t, int page, int id, const std::vector<Column>& cols, std::vector<int> toneCols) {
    t.Create(g_main, id);
    t.toneCols = std::move(toneCols);
    t.SetColumns(cols);
    g_pageCtrls[page].push_back(t.hwnd);
}

static void CreateControls() {
    g_sidebar = CreateSidebar(g_main);
    g_dash = CreateDashboard(g_main);
    g_search = CreateBoxedEdit(g_main, IDC_SEARCH);

    // Студенты
    AddButton(PAGE_STUDENTS, true, IDC_STUD_ADD, L"Добавить", 0xE710, BTN_PRIMARY, 140);
    AddButton(PAGE_STUDENTS, true, IDC_STUD_EDIT, L"Изменить", 0xE70F, BTN_SECONDARY, 136);
    AddButton(PAGE_STUDENTS, true, IDC_STUD_DEL, L"Удалить", 0xE74D, BTN_DANGER, 124);
    AddButton(PAGE_STUDENTS, true, IDC_STUD_CARD, L"Карточка", 0xE77B, BTN_SECONDARY, 136, false);
    AddButton(PAGE_STUDENTS, true, IDC_STUD_IMPORT, L"Импорт", 0xE8B5, BTN_SECONDARY, 120);
    g_cbStudGroup = AddFilter(PAGE_STUDENTS, IDC_STUD_GROUP, L"Группа:", 150);
    CreateTable(g_tStud, PAGE_STUDENTS, IDC_TBL_STUD,
                {{L"№ зачётки", 96}, {L"ФИО студента", 270}, {L"Группа", 80}, {L"Курс", 56, LVCFMT_CENTER},
                 {L"Оценок", 70, LVCFMT_CENTER}, {L"Ср. балл", 80, LVCFMT_CENTER}, {L"GPA", 66, LVCFMT_CENTER},
                 {L"Статус", 170}},
                {7});
    g_tStud.onActivate = [] { if (g_tStud.SelectedId() >= 0) ShowStudentCard(g_main, g_tStud.SelectedId()); };
    g_tStud.onDelete = DeleteStudent;

    // Дисциплины
    AddButton(PAGE_SUBJECTS, true, IDC_SUBJ_ADD, L"Добавить", 0xE710, BTN_PRIMARY, 140);
    AddButton(PAGE_SUBJECTS, true, IDC_SUBJ_EDIT, L"Изменить", 0xE70F, BTN_SECONDARY, 136);
    AddButton(PAGE_SUBJECTS, true, IDC_SUBJ_DEL, L"Удалить", 0xE74D, BTN_DANGER, 124);
    CreateTable(g_tSubj, PAGE_SUBJECTS, IDC_TBL_SUBJ,
                {{L"Дисциплина", 240}, {L"Преподаватель", 180}, {L"Кредиты", 76, LVCFMT_CENTER},
                 {L"Студентов", 86, LVCFMT_CENTER}, {L"Оценок", 76, LVCFMT_CENTER}, {L"Ср. балл", 80, LVCFMT_CENTER},
                 {L"Буква", 64, LVCFMT_CENTER}, {L"Задолжников", 100, LVCFMT_CENTER}},
                {6});
    g_tSubj.onActivate = EditSubject;
    g_tSubj.onDelete = DeleteSubject;

    // Журнал оценок
    AddButton(PAGE_GRADES, true, IDC_GRADE_ADD, L"Выставить оценку", 0xE710, BTN_PRIMARY, 196);
    AddButton(PAGE_GRADES, true, IDC_GRADE_EDIT, L"Изменить", 0xE70F, BTN_SECONDARY, 136);
    AddButton(PAGE_GRADES, true, IDC_GRADE_DEL, L"Удалить", 0xE74D, BTN_DANGER, 124);
    g_cbGradeGroup = AddFilter(PAGE_GRADES, IDC_GRADE_GROUP, L"Группа:", 130);
    g_cbGradeSubj = AddFilter(PAGE_GRADES, IDC_GRADE_SUBJ, L"Дисциплина:", 220);
    CreateTable(g_tGrade, PAGE_GRADES, IDC_TBL_GRADE,
                {{L"Дата", 92}, {L"Студент", 230}, {L"Группа", 70}, {L"Дисциплина", 200}, {L"Вид контроля", 160},
                 {L"Баллы", 60, LVCFMT_CENTER}, {L"Буква", 56, LVCFMT_CENTER}, {L"Оценка", 176}},
                {5, 6, 7});
    g_tGrade.onActivate = EditGrade;
    g_tGrade.onDelete = DeleteGrade;

    // Отчёты
    // слева — вид отчёта и фильтры (подписи не нужны: пункты «Все группы» и т. п. говорят сами за себя)
    auto leftCombo = [](int id, int w) {
        HWND h = CreateCombo(g_main, id);
        g_left[PAGE_REPORTS].push_back({h, w, L"", true});
        g_pageCtrls[PAGE_REPORTS].push_back(h);
        return h;
    };
    g_cbRepType = leftCombo(IDC_REP_TYPE, 250);
    for (auto* s : kReportNames) SendMessageW(g_cbRepType, CB_ADDSTRING, 0, (LPARAM)s);
    SendMessageW(g_cbRepType, CB_SETCURSEL, 0, 0);
    g_cbRepGroup = leftCombo(IDC_REP_GROUP, 136);
    g_cbRepSubj = leftCombo(IDC_REP_SUBJ, 210);
    AddButton(PAGE_REPORTS, false, IDC_REP_PRINT, L"Печать", 0xE749, BTN_SECONDARY, 120, false);
    AddButton(PAGE_REPORTS, false, IDC_REP_EXPORT, L"В Excel", 0xEDE1, BTN_PRIMARY, 132, false);
    g_tRep.Create(g_main, IDC_TBL_REP);
    g_pageCtrls[PAGE_REPORTS].push_back(g_tRep.hwnd);
    g_tRep.onActivate = [] {
        int t = (int)SendMessageW(g_cbRepType, CB_GETCURSEL, 0, 0);
        if ((t == REP_RATING || t == REP_DEBTORS || t == REP_SHEET) && g_tRep.SelectedId() >= 0)
            ShowStudentCard(g_main, g_tRep.SelectedId());
    };

    RebuildFilters();
}

// ====================================================== Оконная процедура ===
static LRESULT CALLBACK MainProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    LRESULT od = 0;
    if (HandleComboOwnerDraw(m, l, od)) return od;
    switch (m) {
        case WM_CREATE:
            g_main = h;
            CreateControls();
            g_page = std::clamp(IniInt(L"Window", L"Page", PAGE_HOME), 0, kNavCount - 1);
            SetRole(g_readOnly);  // показывает сохранённый раздел с учётом роли
            return 0;
        case WM_SIZE:
            if (g_sidebar) {
                DoLayout();
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        case WM_GETMINMAXINFO:
            ((MINMAXINFO*)l)->ptMinTrackSize = {S(1280), S(720)};
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            PaintMain();
            return 0;
        case WM_NOTIFY: {
            LRESULT res = 0;
            for (Table* t : {&g_tStud, &g_tSubj, &g_tGrade, &g_tRep})
                if (t->HandleNotify((NMHDR*)l, res)) return res;
            break;
        }
        case WM_COMMAND: {
            int id = LOWORD(w), code = HIWORD(w);
            if (id >= IDC_NAV_BASE && id < IDC_NAV_BASE + kNavCount) {
                ShowPage(id - IDC_NAV_BASE);
                return 0;
            }
            switch (id) {
                case IDC_NAV_ABOUT: ShowAbout(); return 0;
                case IDC_NAV_USER: Login(h); return 0;
                case IDC_NAV_PASSWORD: ChangePassword(); return 0;
                case IDC_STUD_IMPORT: ImportStudents(); return 0;
                case IDC_REP_PRINT: PrintReport(); return 0;
                case IDC_SEARCH:
                    if (code == EN_CHANGE && !g_suppressSearch) RefreshPage(g_page);
                    if (code == EN_SETFOCUS || code == EN_KILLFOCUS) {
                        RECT r = g_lay.search;
                        InflateRect(&r, S(4), S(4));
                        InvalidateRect(h, &r, FALSE);
                    }
                    return 0;
                case IDC_STUD_GROUP:
                case IDC_GRADE_GROUP:
                case IDC_GRADE_SUBJ:
                case IDC_REP_TYPE:
                    // ведомость составляется по одной дисциплине — сразу подставляем первую
                    if (code == CBN_SELCHANGE && SendMessageW(g_cbRepType, CB_GETCURSEL, 0, 0) == REP_SHEET &&
                        SendMessageW(g_cbRepSubj, CB_GETCURSEL, 0, 0) <= 0 &&
                        SendMessageW(g_cbRepSubj, CB_GETCOUNT, 0, 0) > 1)
                        SendMessageW(g_cbRepSubj, CB_SETCURSEL, 1, 0);
                    if (code == CBN_SELCHANGE) RefreshPage(g_page);
                    return 0;
                case IDC_REP_GROUP:
                case IDC_REP_SUBJ:
                    if (code == CBN_SELCHANGE) RefreshPage(g_page);
                    return 0;
                case IDC_STUD_ADD: AddStudent(); return 0;
                case IDC_STUD_EDIT: EditStudent(); return 0;
                case IDC_STUD_DEL: DeleteStudent(); return 0;
                case IDC_STUD_CARD:
                    if (RequireSelection(g_tStud.SelectedId(), L"студента")) ShowStudentCard(h, g_tStud.SelectedId());
                    return 0;
                case IDC_SUBJ_ADD: AddSubject(); return 0;
                case IDC_SUBJ_EDIT: EditSubject(); return 0;
                case IDC_SUBJ_DEL: DeleteSubject(); return 0;
                case IDC_GRADE_ADD: AddGrade(); return 0;
                case IDC_GRADE_EDIT: EditGrade(); return 0;
                case IDC_GRADE_DEL: DeleteGrade(); return 0;
                case IDC_REP_EXPORT: ExportReport(); return 0;
            }
            break;
        }
        case WM_CLOSE:
            SaveWindowState();
            DestroyWindow(h);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// Горячие клавиши главного окна
static bool HandleHotkey(const MSG& msg) {
    if (msg.message != WM_KEYDOWN || GetKeyState(VK_CONTROL) >= 0) return false;
    if (GetAncestor(msg.hwnd, GA_ROOT) != g_main) return false;
    if (msg.wParam >= '1' && msg.wParam <= '5') {
        ShowPage((int)(msg.wParam - '1'));
        return true;
    }
    if (msg.wParam == 'F' && g_page != PAGE_HOME) { SetFocus(g_search); return true; }
    if (msg.wParam == 'P' && g_page == PAGE_REPORTS) { PrintReport(); return true; }
    if (msg.wParam == 'N') {
        if (g_page == PAGE_STUDENTS) AddStudent();
        else if (g_page == PAGE_SUBJECTS) AddSubject();
        else if (g_page == PAGE_GRADES) AddGrade();
        else return false;
        return true;
    }
    return false;
}

// ============================================================ Точка входа ===
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_DATE_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    InitUi(hInst);
    RegisterViewClasses();

    // Файл данных лежит рядом с exe
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    g_dataPath = exe;
    g_dataPath = g_dataPath.substr(0, g_dataPath.find_last_of(L"\\/") + 1) + L"data.txt";
    g_settingsPath = g_dataPath.substr(0, g_dataPath.size() - 8) + L"settings.ini";
    if (!g_db.Load(g_dataPath)) {
        g_db.FillDemo();
        g_db.Save(g_dataPath);
    }

    // Вход в систему: преподаватель (с паролем) или режим просмотра
    if (!Login(nullptr)) {
        ShutdownUi();
        return 0;
    }

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = MainProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"SgMainWindow";
    wc.hIcon = MakeAppIcon(GetSystemMetrics(SM_CXICON));
    wc.hIconSm = MakeAppIcon(GetSystemMetrics(SM_CXSMICON));
    RegisterClassExW(&wc);

    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int ww = std::min(S(1360), (int)(work.right - work.left));
    int wh = std::min(S(840), (int)(work.bottom - work.top));
    int wx = work.left + (work.right - work.left - ww) / 2, wy = work.top + (work.bottom - work.top - wh) / 2;
    // восстанавливаем положение окна, если оно сохранено и видно на одном из мониторов
    RECT saved{IniInt(L"Window", L"Left", 0), IniInt(L"Window", L"Top", 0), 0, 0};
    saved.right = saved.left + IniInt(L"Window", L"Width", 0);
    saved.bottom = saved.top + IniInt(L"Window", L"Height", 0);
    if (saved.right - saved.left >= S(600) && MonitorFromRect(&saved, MONITOR_DEFAULTTONULL)) {
        wx = saved.left; wy = saved.top;
        ww = saved.right - saved.left; wh = saved.bottom - saved.top;
    }
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Учёт успеваемости студентов",
                                WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, wx, wy, ww, wh, nullptr, nullptr, hInst, nullptr);
    ShowWindow(hwnd, IniInt(L"Window", L"Maximized", 0) ? SW_SHOWMAXIMIZED : nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (HandleHotkey(msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    ShutdownUi();
    return (int)msg.wParam;
}
