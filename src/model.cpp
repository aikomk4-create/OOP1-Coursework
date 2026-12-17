// model.cpp — реализация модели данных, хранения в файле и расчётов
#define NOMINMAX
#include <windows.h>
#include "model.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

const wchar_t* const kControlTypes[] = {
    L"Рубежный контроль 1", L"Рубежный контроль 2", L"Экзамен",
    L"Курсовая работа", L"Практика"};
const int kControlTypeCount = 5;

// ---------------------------------------------------------------------------
// Шкала оценивания (кредитная технология обучения)
// ---------------------------------------------------------------------------
LetterInfo LetterFor(double points) {
    int p = (int)std::floor(points + 0.5);
    if (p >= 95) return {L"A", 4.00, L"Отлично", TONE_GOOD};
    if (p >= 90) return {L"A-", 3.67, L"Отлично", TONE_GOOD};
    if (p >= 85) return {L"B+", 3.33, L"Хорошо", TONE_OK};
    if (p >= 80) return {L"B", 3.00, L"Хорошо", TONE_OK};
    if (p >= 75) return {L"B-", 2.67, L"Хорошо", TONE_OK};
    if (p >= 70) return {L"C+", 2.33, L"Удовлетворительно", TONE_WARN};
    if (p >= 65) return {L"C", 2.00, L"Удовлетворительно", TONE_WARN};
    if (p >= 60) return {L"C-", 1.67, L"Удовлетворительно", TONE_WARN};
    if (p >= 55) return {L"D+", 1.33, L"Удовлетворительно", TONE_WARN};
    if (p >= 50) return {L"D", 1.00, L"Удовлетворительно", TONE_WARN};
    return {L"F", 0.00, L"Неудовлетворительно", TONE_BAD};
}

std::wstring StatusOf(const StudentStats& st, int* tone) {
    int t = TONE_NONE;
    std::wstring s;
    if (st.gradeCount == 0) { s = L"Нет оценок"; }
    else if (st.debts > 0) { s = L"Есть задолженности"; t = TONE_BAD; }
    else if (st.avg >= 90) { s = L"Отличник"; t = TONE_GOOD; }
    else if (st.avg >= 75) { s = L"Хорошист"; t = TONE_OK; }
    else { s = L"Удовлетворительно"; t = TONE_WARN; }
    if (tone) *tone = t;
    return s;
}

std::wstring Fmt1(double v) { wchar_t b[32]; swprintf_s(b, L"%.1f", v); return b; }
std::wstring Fmt2(double v) { wchar_t b[32]; swprintf_s(b, L"%.2f", v); return b; }

std::wstring DateToRu(const std::wstring& iso) {
    if (iso.size() != 10) return iso;
    return iso.substr(8, 2) + L"." + iso.substr(5, 2) + L"." + iso.substr(0, 4);
}

std::wstring TodayIso() {
    SYSTEMTIME t; GetLocalTime(&t);
    wchar_t b[16]; swprintf_s(b, L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay);
    return b;
}

// ---------------------------------------------------------------------------
// Преобразование кодировок (файл хранится в UTF-8)
// ---------------------------------------------------------------------------
static std::wstring FromUtf8(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

static std::string ToUtf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

// Табуляция и переводы строк — служебные символы формата, заменяем пробелами
static std::wstring Clean(std::wstring s) {
    for (auto& c : s) if (c == L'\t' || c == L'\r' || c == L'\n') c = L' ';
    return s;
}

static std::vector<std::wstring> Split(const std::wstring& line, wchar_t sep) {
    std::vector<std::wstring> parts;
    std::wstring cur;
    for (wchar_t c : line) {
        if (c == sep) { parts.push_back(cur); cur.clear(); }
        else cur += c;
    }
    parts.push_back(cur);
    return parts;
}

static int ToInt(const std::wstring& s) { return _wtoi(s.c_str()); }

// ---------------------------------------------------------------------------
// Загрузка / сохранение
// Формат: текстовый файл UTF-8, секции #STUDENTS, #SUBJECTS, #GRADES,
// поля разделены табуляцией.
// ---------------------------------------------------------------------------
bool Database::Load(const std::wstring& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::stringstream ss; ss << f.rdbuf();
    std::string raw = ss.str();
    if (raw.size() >= 3 && (unsigned char)raw[0] == 0xEF) raw = raw.substr(3);  // BOM
    std::wstring text = FromUtf8(raw);

    students.clear(); subjects.clear(); grades.clear();
    int section = 0;
    for (auto& line0 : Split(text, L'\n')) {
        std::wstring line = line0;
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        if (line.empty()) continue;
        if (line == L"#STUDENTS") { section = 1; continue; }
        if (line == L"#SUBJECTS") { section = 2; continue; }
        if (line == L"#GRADES") { section = 3; continue; }
        auto p = Split(line, L'\t');
        if (section == 1 && p.size() >= 5) {
            Student s; s.id = ToInt(p[0]); s.fio = p[1]; s.recordBook = p[2];
            s.group = p[3]; s.course = ToInt(p[4]);
            students.push_back(s);
        } else if (section == 2 && p.size() >= 4) {
            Subject s; s.id = ToInt(p[0]); s.name = p[1]; s.teacher = p[2]; s.credits = ToInt(p[3]);
            subjects.push_back(s);
        } else if (section == 3 && p.size() >= 6) {
            Grade g; g.id = ToInt(p[0]); g.studentId = ToInt(p[1]); g.subjectId = ToInt(p[2]);
            g.type = p[3]; g.date = p[4]; g.points = ToInt(p[5]);
            grades.push_back(g);
        }
    }
    nextStudentId_ = nextSubjectId_ = nextGradeId_ = 1;
    for (auto& s : students) nextStudentId_ = std::max(nextStudentId_, s.id + 1);
    for (auto& s : subjects) nextSubjectId_ = std::max(nextSubjectId_, s.id + 1);
    for (auto& g : grades) nextGradeId_ = std::max(nextGradeId_, g.id + 1);
    return true;
}

bool Database::Save(const std::wstring& path) const {
    std::wstringstream w;
    w << L"#STUDENTS\n";
    for (auto& s : students)
        w << s.id << L'\t' << Clean(s.fio) << L'\t' << Clean(s.recordBook) << L'\t'
          << Clean(s.group) << L'\t' << s.course << L'\n';
    w << L"#SUBJECTS\n";
    for (auto& s : subjects)
        w << s.id << L'\t' << Clean(s.name) << L'\t' << Clean(s.teacher) << L'\t' << s.credits << L'\n';
    w << L"#GRADES\n";
    for (auto& g : grades)
        w << g.id << L'\t' << g.studentId << L'\t' << g.subjectId << L'\t' << Clean(g.type) << L'\t'
          << g.date << L'\t' << g.points << L'\n';

    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    std::string data = ToUtf8(w.str());
    f.write(data.data(), (std::streamsize)data.size());
    return (bool)f;
}

// ---------------------------------------------------------------------------
// CRUD
// ---------------------------------------------------------------------------
int Database::AddStudent(Student s) { s.id = nextStudentId_++; students.push_back(s); return s.id; }
int Database::AddSubject(Subject s) { s.id = nextSubjectId_++; subjects.push_back(s); return s.id; }
int Database::AddGrade(Grade g) { g.id = nextGradeId_++; grades.push_back(g); return g.id; }

template <class T> static T* FindById(std::vector<T>& v, int id) {
    for (auto& x : v) if (x.id == id) return &x;
    return nullptr;
}
Student* Database::FindStudent(int id) { return FindById(students, id); }
Subject* Database::FindSubject(int id) { return FindById(subjects, id); }
Grade* Database::FindGrade(int id) { return FindById(grades, id); }
const Student* Database::FindStudent(int id) const { return const_cast<Database*>(this)->FindStudent(id); }
const Subject* Database::FindSubject(int id) const { return const_cast<Database*>(this)->FindSubject(id); }

void Database::RemoveStudent(int id) {
    students.erase(std::remove_if(students.begin(), students.end(), [&](auto& s) { return s.id == id; }), students.end());
    grades.erase(std::remove_if(grades.begin(), grades.end(), [&](auto& g) { return g.studentId == id; }), grades.end());
}
void Database::RemoveSubject(int id) {
    subjects.erase(std::remove_if(subjects.begin(), subjects.end(), [&](auto& s) { return s.id == id; }), subjects.end());
    grades.erase(std::remove_if(grades.begin(), grades.end(), [&](auto& g) { return g.subjectId == id; }), grades.end());
}
void Database::RemoveGrade(int id) {
    grades.erase(std::remove_if(grades.begin(), grades.end(), [&](auto& g) { return g.id == id; }), grades.end());
}

int Database::CountGradesOfStudent(int id) const {
    return (int)std::count_if(grades.begin(), grades.end(), [&](auto& g) { return g.studentId == id; });
}
int Database::CountGradesOfSubject(int id) const {
    return (int)std::count_if(grades.begin(), grades.end(), [&](auto& g) { return g.subjectId == id; });
}

std::vector<std::wstring> Database::Groups() const {
    std::set<std::wstring> s;
    for (auto& st : students) if (!st.group.empty()) s.insert(st.group);
    return {s.begin(), s.end()};
}

// ---------------------------------------------------------------------------
// Расчёт показателей
// Итог по дисциплине = среднее арифметическое всех оценок студента по ней.
// Средний балл студента = среднее итогов по дисциплинам.
// GPA = сумма(GPA-балл итога × кредиты) / сумма кредитов.
// Задолженность — дисциплина с итогом ниже 50 баллов.
// ---------------------------------------------------------------------------
SubjectResult CalcResult(int subjectId, const std::vector<const Grade*>& list) {
    SubjectResult r;
    r.subjectId = subjectId;
    int rdSum = 0, rdCount = 0;
    for (const Grade* g : list) {
        r.count++;
        for (int i = 0; i < 3; i++)
            if (g->type == kControlTypes[i]) r.byType[i] = g->points;
        if (g->type == kControlTypes[2]) r.exam = g->points;  // экзамен
        else { rdSum += g->points; rdCount++; }               // текущий контроль
    }
    if (rdCount) r.rd = (double)rdSum / rdCount;
    if (r.exam >= 0) {
        r.isFinal = true;
        r.score = rdCount ? r.rd * kRdWeight + r.exam * kExamWeight : r.exam;
    } else {
        r.score = rdCount ? r.rd : 0;  // предварительный итог
    }
    return r;
}

std::vector<SubjectResult> Database::StudentResults(int studentId) const {
    std::map<int, std::vector<const Grade*>> bySubject;
    for (auto& g : grades)
        if (g.studentId == studentId) bySubject[g.subjectId].push_back(&g);
    std::vector<SubjectResult> res;
    for (auto& [id, list] : bySubject) res.push_back(CalcResult(id, list));
    return res;
}

StudentStats Database::CalcStudent(int studentId) const {
    StudentStats st; st.studentId = studentId;
    auto results = StudentResults(studentId);
    double sumScore = 0, sumGp = 0; int sumCredits = 0;
    for (auto& r : results) {
        st.gradeCount += r.count;
        sumScore += r.score;
        const Subject* sub = FindSubject(r.subjectId);
        int cr = sub ? std::max(1, sub->credits) : 1;
        sumGp += LetterFor(r.score).gp * cr;
        sumCredits += cr;
        if (r.score < 50) st.debts++;
    }
    st.subjectCount = (int)results.size();
    if (!results.empty()) {
        st.avg = sumScore / results.size();
        st.gpa = sumCredits ? sumGp / sumCredits : 0;
    }
    return st;
}

// Показатели дисциплины считаются по итоговым баллам студентов
SubjectStats Database::CalcSubject(int subjectId, const std::wstring& groupFilter) const {
    SubjectStats st; st.subjectId = subjectId;
    std::map<int, std::vector<const Grade*>> perStudent;
    for (auto& g : grades) {
        if (g.subjectId != subjectId) continue;
        if (!groupFilter.empty()) {
            const Student* s = FindStudent(g.studentId);
            if (!s || s->group != groupFilter) continue;
        }
        st.gradeCount++;
        perStudent[g.studentId].push_back(&g);
    }
    st.studentCount = (int)perStudent.size();
    double sum = 0; bool first = true;
    for (auto& [id, list] : perStudent) {
        SubjectResult r = CalcResult(subjectId, list);
        int p = (int)std::floor(r.score + 0.5);
        sum += r.score;
        if (first) { st.minPoints = st.maxPoints = p; first = false; }
        st.minPoints = std::min(st.minPoints, p);
        st.maxPoints = std::max(st.maxPoints, p);
        if (r.score < kPassPoints) st.debtors++;
    }
    if (st.studentCount) st.avg = sum / st.studentCount;
    return st;
}

const Grade* Database::FindGradeOf(int studentId, int subjectId, const std::wstring& type) const {
    for (auto& g : grades)
        if (g.studentId == studentId && g.subjectId == subjectId && g.type == type) return &g;
    return nullptr;
}

// ---------------------------------------------------------------------------
// Импорт студентов из CSV
// ---------------------------------------------------------------------------
int Database::ImportStudentsCsv(const std::wstring& text, std::vector<std::wstring>& skipped) {
    int added = 0, lineNo = 0;
    for (auto line : Split(text, L'\n')) {
        ++lineNo;
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        if (line.find_first_not_of(L" ;,\t") == std::wstring::npos) continue;
        wchar_t sep = line.find(L';') != std::wstring::npos ? L';' : L',';
        auto p = Split(line, sep);
        for (auto& c : p) {  // убираем кавычки и пробелы по краям
            if (c.size() >= 2 && c.front() == L'"' && c.back() == L'"') c = c.substr(1, c.size() - 2);
            size_t a = c.find_first_not_of(L" \t"), b = c.find_last_not_of(L" \t");
            c = a == std::wstring::npos ? L"" : c.substr(a, b - a + 1);
        }
        if (lineNo == 1 && (p[0] == L"ФИО" || p[0].find(L"ФИО") == 0)) continue;  // заголовок
        std::wstring where = L"Строка " + std::to_wstring(lineNo) + L": ";
        if (p.size() < 2 || p[0].empty() || p[1].empty()) {
            skipped.push_back(where + L"нужно указать как минимум ФИО и группу");
            continue;
        }
        Student s;
        s.fio = Clean(p[0]);
        s.group = Clean(p[1]);
        s.course = p.size() > 2 ? ToInt(p[2]) : 1;
        if (s.course < 1 || s.course > 5) s.course = 1;
        s.recordBook = p.size() > 3 ? Clean(p[3]) : L"";
        bool dup = false;
        for (auto& o : students)
            if ((o.fio == s.fio && o.group == s.group) || (!s.recordBook.empty() && o.recordBook == s.recordBook))
                dup = true;
        if (dup) {
            skipped.push_back(where + s.fio + L" — уже есть в базе");
            continue;
        }
        AddStudent(s);
        added++;
    }
    return added;
}

std::wstring HashPassword(const std::wstring& password) {
    unsigned long long h = 1469598103934665603ull;  // FNV-1a 64
    std::wstring salted = L"uchet-uspevaemosti:" + password;
    for (wchar_t c : salted) {
        h ^= (unsigned long long)c;
        h *= 1099511628211ull;
    }
    wchar_t buf[32];
    swprintf_s(buf, L"%016llx", h);
    return buf;
}

// ---------------------------------------------------------------------------
// Демонстрационные данные
// ---------------------------------------------------------------------------
void Database::FillDemo() {
    students.clear(); subjects.clear(); grades.clear();
    nextStudentId_ = nextSubjectId_ = nextGradeId_ = 1;

    struct S { const wchar_t* fio; const wchar_t* group; int course; int level; };
    const S demo[] = {
        {L"Абдрахманов Ерлан Маратович", L"ИС-23", 3, 88},
        {L"Ахметова Дана Сериковна", L"ИС-23", 3, 95},
        {L"Бекова Алия Нурлановна", L"ИС-23", 3, 79},
        {L"Жумабаев Арман Кайратович", L"ИС-23", 3, 62},
        {L"Иванов Дмитрий Сергеевич", L"ИС-23", 3, 71},
        {L"Касымова Мадина Ерболовна", L"ИС-24", 2, 91},
        {L"Ким Виктория Андреевна", L"ИС-24", 2, 84},
        {L"Нурланов Тимур Асланович", L"ИС-24", 2, 50},
        {L"Омарова Айгуль Бахытовна", L"ИС-24", 2, 76},
        {L"Петров Алексей Игоревич", L"ИС-24", 2, 67},
        {L"Сагинтаев Данияр Муратович", L"ВТ-25", 1, 82},
        {L"Смагулова Жанна Талгатовна", L"ВТ-25", 1, 93},
        {L"Тулегенов Азамат Бауыржанович", L"ВТ-25", 1, 47},
        {L"Утепова Камила Маратовна", L"ВТ-25", 1, 86},
        {L"Шайкенов Нурсултан Ержанович", L"ВТ-25", 1, 73},
    };
    struct D { const wchar_t* name; const wchar_t* teacher; int credits; };
    const D subj[] = {
        {L"Программирование на C++", L"Сейткали Б.М.", 5},
        {L"Базы данных", L"Оспанова Г.К.", 5},
        {L"Математический анализ", L"Иманбеков Р.Т.", 4},
        {L"Компьютерные сети", L"Лебедев А.В.", 3},
        {L"Операционные системы", L"Ким С.В.", 4},
        {L"Английский язык", L"Нургалиева А.С.", 3},
    };
    for (auto& d : subj) AddSubject({0, d.name, d.teacher, d.credits});

    unsigned seed = 20260901;
    auto rnd = [&](int lo, int hi) {
        seed = seed * 1103515245u + 12345u;
        return lo + (int)((seed >> 16) % (unsigned)(hi - lo + 1));
    };
    const wchar_t* dates[3] = {L"2026-10-12", L"2026-11-16", L"2026-12-04"};

    int n = 0;
    for (auto& s : demo) {
        ++n;
        wchar_t rb[32];
        swprintf_s(rb, L"%02d-%04d", 26 - s.course, 1000 + n);
        int sid = AddStudent({0, s.fio, rb, s.group, s.course});
        for (auto& sub : subjects) {
            int bias = rnd(-8, 8);
            for (int t = 0; t < 3; t++) {
                int p = std::clamp(s.level + bias + rnd(-6, 6), 20, 100);
                std::wstring date = dates[t];
                date[9] = (wchar_t)(L'0' + (sub.id % 9));  // у каждой дисциплины свой день
                AddGrade({0, sid, sub.id, kControlTypes[t], date, p});
            }
        }
    }
}
