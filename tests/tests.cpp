// tests.cpp — модульные тесты расчётной части приложения
// Запуск: bin\tests.exe (консоль). Код возврата 0 — все тесты пройдены.
#include "../src/model.h"
#include "../src/print.h"
#include <cmath>
#include <cstdio>
#include <iostream>
#include <string>

static int g_passed = 0, g_failed = 0;

static std::string U8(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

static void Check(bool ok, const std::wstring& name) {
    (ok ? g_passed : g_failed)++;
    std::cout << (ok ? "  [OK]   " : "  [FAIL] ") << U8(name) << "\n";
}

static bool Near(double a, double b) { return std::fabs(a - b) < 1e-6; }

static void Section(const wchar_t* title) { std::cout << "\n" << U8(title) << "\n"; }

static Grade G(int student, int subject, int typeIndex, int points) {
    return {0, student, subject, kControlTypes[typeIndex], L"2026-12-01", points};
}

// ------------------------------------------------------------------------
static void TestLetterScale() {
    Section(L"Шкала оценивания");
    Check(std::wstring(LetterFor(100).letter) == L"A" && Near(LetterFor(100).gp, 4.0), L"100 баллов → A, 4.00");
    Check(std::wstring(LetterFor(95).letter) == L"A", L"95 баллов → A (нижняя граница)");
    Check(std::wstring(LetterFor(94).letter) == L"A-", L"94 балла → A-");
    Check(std::wstring(LetterFor(85).letter) == L"B+" && Near(LetterFor(85).gp, 3.33), L"85 баллов → B+, 3.33");
    Check(std::wstring(LetterFor(50).letter) == L"D" && Near(LetterFor(50).gp, 1.0), L"50 баллов → D, 1.00");
    Check(std::wstring(LetterFor(49).letter) == L"F" && Near(LetterFor(49).gp, 0.0), L"49 баллов → F, 0.00");
    Check(std::wstring(LetterFor(49.5).letter) == L"D", L"49.5 округляется до 50 → D");
    Check(std::wstring(LetterFor(0).trad) == L"Неудовлетворительно", L"0 баллов → «Неудовлетворительно»");
}

static void TestFinalFormula() {
    Section(L"Итоговая оценка (РД × 0,6 + Экзамен × 0,4)");
    Grade a = G(1, 1, 0, 80), b = G(1, 1, 1, 90), e = G(1, 1, 2, 70);
    SubjectResult r = CalcResult(1, {&a, &b, &e});
    Check(Near(r.rd, 85.0), L"РД = (80 + 90) / 2 = 85");
    Check(Near(r.score, 79.0) && r.isFinal, L"Итог = 85×0,6 + 70×0,4 = 79, итог окончательный");
    Check(std::wstring(LetterFor(r.score).letter) == L"B-", L"79 баллов → буквенная оценка B-");

    Grade c = G(1, 1, 0, 40), d = G(1, 1, 1, 50);
    SubjectResult r2 = CalcResult(1, {&c, &d});
    Check(Near(r2.rd, 45.0) && !r2.isFinal && !r2.Admitted(), L"Без экзамена: РД 45 — нет допуска, итог предварительный");

    Grade x = G(1, 1, 0, 60), y = G(1, 1, 1, 40);
    Check(CalcResult(1, {&x, &y}).Admitted(), L"РД = 50 — допуск к экзамену есть");

    Grade only = G(1, 1, 2, 90);
    Check(Near(CalcResult(1, {&only}).score, 90.0), L"Только экзамен: итог = баллу за экзамен");

    Grade k = G(1, 1, 3, 100), p = G(1, 1, 0, 80), ex = G(1, 1, 2, 50);
    Check(Near(CalcResult(1, {&k, &p, &ex}).score, 90 * 0.6 + 50 * 0.4), L"Курсовая работа входит в РД");
}

static void TestStudentStats() {
    Section(L"Показатели студента");
    Database db;
    int s = db.AddStudent({0, L"Иванов Иван", L"01", L"ИС-1", 1});
    int m1 = db.AddSubject({0, L"Математика", L"", 5});
    int m2 = db.AddSubject({0, L"Физика", L"", 1});
    db.AddGrade(G(s, m1, 2, 95));  // только экзамен: итог 95 → A (4.0)
    db.AddGrade(G(s, m2, 2, 49));  // итог 49 → F (0.0) — задолженность
    StudentStats st = db.CalcStudent(s);
    Check(Near(st.avg, 72.0), L"Средний балл = (95 + 49) / 2 = 72");
    Check(Near(st.gpa, 4.0 * 5 / 6), L"GPA взвешен по кредитам: (4.0×5 + 0×1) / 6 = 3.33");
    Check(st.debts == 1, L"Задолженность по дисциплине с итогом < 50");
    int tone = 0;
    Check(StatusOf(st, &tone) == L"Есть задолженности" && tone == TONE_BAD, L"Статус «Есть задолженности»");

    StudentStats empty = db.CalcStudent(db.AddStudent({0, L"Новый Студент", L"", L"ИС-1", 1}));
    Check(empty.gradeCount == 0 && StatusOf(empty, nullptr) == L"Нет оценок", L"Студент без оценок — «Нет оценок»");

    SubjectStats ss = db.CalcSubject(m2);
    Check(ss.debtors == 1 && ss.studentCount == 1, L"По дисциплине «Физика» один задолжник");
}

static void TestStorage() {
    Section(L"Хранение данных");
    Database db;
    db.FillDemo();
    Check(db.students.size() == 15 && db.subjects.size() == 6 && db.grades.size() == 270,
          L"Демо-данные: 15 студентов, 6 дисциплин, 270 оценок");

    db.students[0].fio = L"Тест\tс табуляцией";  // служебный символ формата
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring path = std::wstring(tmp) + L"sg_test_data.txt";
    Check(db.Save(path), L"Сохранение в файл");
    Database db2;
    Check(db2.Load(path), L"Загрузка из файла");
    Check(db2.students.size() == 15 && db2.grades.size() == 270, L"После загрузки количество записей совпадает");
    Check(db2.students[1].fio == db.students[1].fio, L"Кириллица сохраняется без искажений");
    Check(db2.students[0].fio == L"Тест с табуляцией", L"Табуляция в тексте заменяется пробелом");
    int newId = db2.AddStudent({0, L"Ещё Один", L"", L"X", 1});
    Check(newId == 16, L"Новые записи получают следующий свободный id");
    DeleteFileW(path.c_str());

    Database missing;
    Check(!missing.Load(L"Z:\\нет\\такого\\файла.txt"), L"Отсутствующий файл — Load возвращает false");

    int sid = db.students[2].id;
    int before = (int)db.grades.size(), own = db.CountGradesOfStudent(sid);
    db.RemoveStudent(sid);
    Check(!db.FindStudent(sid) && (int)db.grades.size() == before - own, L"Удаление студента удаляет его оценки");
    int subj = db.subjects[0].id;
    int own2 = db.CountGradesOfSubject(subj);
    before = (int)db.grades.size();
    db.RemoveSubject(subj);
    Check((int)db.grades.size() == before - own2, L"Удаление дисциплины удаляет её оценки");
}

static void TestImport() {
    Section(L"Импорт студентов из CSV");
    Database db;
    db.AddStudent({0, L"Существующий Студент", L"01-0001", L"ИС-1", 1});
    std::wstring csv =
        L"ФИО;Группа;Курс;№ зачётки\r\n"
        L"Петров Пётр Петрович;ИС-2;2;02-0002\r\n"
        L"\"Сидорова Анна\";ВТ-1;7;\r\n"     // курс вне диапазона → 1
        L"Существующий Студент;ИС-1;1;\r\n"   // дубликат
        L"Без Группы;;1;\r\n"                 // нет группы
        L"Козлов Олег,ИС-3,3,03-0003\r\n"    // разделитель — запятая
        L"\r\n";
    std::vector<std::wstring> skipped;
    int added = db.ImportStudentsCsv(csv, skipped);
    Check(added == 3, L"Добавлено 3 студента");
    Check(skipped.size() == 2, L"Пропущено 2 строки (дубликат и строка без группы)");
    const Student& anna = db.students[2];
    Check(anna.fio == L"Сидорова Анна" && anna.course == 1, L"Кавычки убираются, неверный курс заменяется на 1");
    Check(db.students.back().group == L"ИС-3", L"Поддерживается разделитель «запятая»");
}

static void TestPassword() {
    Section(L"Пароль преподавателя");
    Check(HashPassword(L"admin") == HashPassword(L"admin"), L"Хеш одного пароля всегда одинаков");
    Check(HashPassword(L"admin") != HashPassword(L"Admin"), L"Разные пароли дают разные хеши");
    Check(HashPassword(L"admin").size() == 16, L"Хеш — 16 шестнадцатеричных символов");
}

static void TestPrint() {
    Section(L"Печать в PDF");
    HDC dc = CreateDCW(L"WINSPOOL", L"Microsoft Print to PDF", nullptr, nullptr);
    if (!dc) {
        std::cout << "  [SKIP] " << U8(L"принтер «Microsoft Print to PDF» не установлен") << "\n";
        return;
    }
    PrintDoc doc;
    doc.title = L"Экзаменационная ведомость";
    doc.subtitle = L"Тестовая печать";
    doc.cols = {{L"№", 40, LVCFMT_CENTER}, {L"ФИО", 250}, {L"Итог", 60, LVCFMT_CENTER}};
    doc.toneCols = {2};
    doc.signatures = true;
    for (int i = 1; i <= 120; i++)
        doc.rows.push_back({i, {std::to_wstring(i), L"Студент " + std::to_wstring(i), std::to_wstring(40 + i % 60)}, i % 4 + 1});
    Check(CountPages(dc, doc) >= 3, L"120 строк занимают несколько страниц");
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring pdf = std::wstring(tmp) + L"sg_test_print.pdf";
    wchar_t keep[MAX_PATH] = L"";  // SG_KEEP_PDF=путь — сохранить PDF для просмотра
    bool keepPdf = GetEnvironmentVariableW(L"SG_KEEP_PDF", keep, MAX_PATH) > 0;
    if (keepPdf) pdf = keep;
    DeleteFileW(pdf.c_str());
    bool ok = RenderDocument(dc, doc, pdf.c_str());
    DeleteDC(dc);
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    bool exists = GetFileAttributesExW(pdf.c_str(), GetFileExInfoStandard, &fa) && fa.nFileSizeLow > 1000;
    Check(ok && exists, L"Документ напечатан в PDF-файл");
    if (!keepPdf) DeleteFileW(pdf.c_str());
}

int main() {
    SetConsoleOutputCP(CP_UTF8);
    std::cout << U8(L"Модульные тесты «Учёт успеваемости студентов»") << "\n";
    TestLetterScale();
    TestFinalFormula();
    TestStudentStats();
    TestStorage();
    TestImport();
    TestPassword();
    TestPrint();
    std::cout << "\n" << U8(L"Итого: пройдено ") << g_passed << U8(L", не пройдено ") << g_failed << "\n";
    return g_failed ? 1 : 0;
}
