// model.h — модель данных приложения «Учёт успеваемости студентов»
// Содержит структуры предметной области (студент, дисциплина, оценка),
// класс Database для хранения/загрузки данных и расчёт показателей успеваемости.
#pragma once
#include <string>
#include <vector>

// Студент
struct Student {
    int id = 0;
    std::wstring fio;         // Фамилия Имя Отчество
    std::wstring recordBook;  // номер зачётной книжки
    std::wstring group;       // учебная группа
    int course = 1;           // курс (1–4)
};

// Учебная дисциплина
struct Subject {
    int id = 0;
    std::wstring name;     // название
    std::wstring teacher;  // преподаватель
    int credits = 3;       // количество кредитов
};

// Оценка студента по дисциплине
struct Grade {
    int id = 0;
    int studentId = 0;
    int subjectId = 0;
    std::wstring type;  // вид контроля (рубежный контроль, экзамен ...)
    std::wstring date;  // дата в формате ГГГГ-ММ-ДД
    int points = 0;     // баллы по 100-балльной шкале
};

// "Тон" значения — используется интерфейсом для раскраски
enum Tone { TONE_NONE = 0, TONE_GOOD, TONE_OK, TONE_WARN, TONE_BAD };

// Перевод баллов в буквенную оценку (кредитная система обучения)
struct LetterInfo {
    const wchar_t* letter;  // A, A-, B+ ...
    double gp;              // цифровой эквивалент (GPA-балл)
    const wchar_t* trad;    // традиционная оценка
    int tone;
};
LetterInfo LetterFor(double points);

// Итог студента по одной дисциплине.
// Рейтинг допуска (РД) — среднее всех оценок текущего контроля (РК1, РК2,
// курсовая, практика). Итог = РД × 0,6 + Экзамен × 0,4.
// Пока экзамена нет, итог предварительный и равен РД.
constexpr double kRdWeight = 0.6;
constexpr double kExamWeight = 0.4;
constexpr int kPassPoints = 50;  // минимальный балл для допуска и сдачи

struct SubjectResult {
    int subjectId = 0;
    int count = 0;       // количество оценок
    double rd = -1;      // рейтинг допуска (-1 — нет оценок текущего контроля)
    int exam = -1;       // экзамен (-1 — не сдавал)
    double score = 0;    // итоговый балл
    bool isFinal = false;  // итог окончательный (экзамен сдан)
    int byType[3] = {-1, -1, -1};  // РК1, РК2, Экзамен (-1 — нет оценки)
    bool Admitted() const { return rd >= kPassPoints; }  // допуск к экзамену
};

// Расчёт итога по оценкам одной дисциплины (вынесен отдельно для тестов)
SubjectResult CalcResult(int subjectId, const std::vector<const Grade*>& grades);

// Сводные показатели студента
struct StudentStats {
    int studentId = 0;
    int gradeCount = 0;    // всего оценок
    int subjectCount = 0;  // дисциплин с оценками
    double avg = 0;        // средний балл
    double gpa = 0;        // GPA (взвешенный по кредитам)
    int debts = 0;         // задолженности (итог < 50)
};

// Сводные показатели дисциплины
struct SubjectStats {
    int subjectId = 0;
    int gradeCount = 0;
    int studentCount = 0;
    double avg = 0;
    int minPoints = 0, maxPoints = 0;
    int debtors = 0;
};

// Стандартные виды контроля
extern const wchar_t* const kControlTypes[];
extern const int kControlTypeCount;

class Database {
public:
    std::vector<Student> students;
    std::vector<Subject> subjects;
    std::vector<Grade> grades;

    bool Load(const std::wstring& path);
    bool Save(const std::wstring& path) const;
    void FillDemo();  // демонстрационные данные для первого запуска

    // CRUD
    int AddStudent(Student s);
    int AddSubject(Subject s);
    int AddGrade(Grade g);
    Student* FindStudent(int id);
    Subject* FindSubject(int id);
    Grade* FindGrade(int id);
    const Student* FindStudent(int id) const;
    const Subject* FindSubject(int id) const;
    void RemoveStudent(int id);  // вместе с оценками
    void RemoveSubject(int id);  // вместе с оценками
    void RemoveGrade(int id);

    int CountGradesOfStudent(int id) const;
    int CountGradesOfSubject(int id) const;
    std::vector<std::wstring> Groups() const;  // список групп (отсортирован)
    const Grade* FindGradeOf(int studentId, int subjectId, const std::wstring& type) const;

    // Импорт студентов из CSV (ФИО;Группа;Курс;№ зачётки). Возвращает число
    // добавленных; пропущенные строки описываются в skipped.
    int ImportStudentsCsv(const std::wstring& text, std::vector<std::wstring>& skipped);

    // Расчёты
    std::vector<SubjectResult> StudentResults(int studentId) const;
    StudentStats CalcStudent(int studentId) const;
    SubjectStats CalcSubject(int subjectId, const std::wstring& groupFilter = L"") const;

private:
    int nextStudentId_ = 1, nextSubjectId_ = 1, nextGradeId_ = 1;
};

// Статус студента по показателям («Отличник», «Хорошист» ...)
std::wstring StatusOf(const StudentStats& st, int* tone);

// Вспомогательные функции форматирования
std::wstring Fmt1(double v);   // 87.5
std::wstring Fmt2(double v);   // 3.67
std::wstring DateToRu(const std::wstring& iso);  // 2026-03-15 -> 15.03.2026
std::wstring TodayIso();
std::wstring HashPassword(const std::wstring& password);  // хеш FNV-1a с «солью»
