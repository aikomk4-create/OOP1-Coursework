// print.h — печать таблиц (ведомостей, отчётов, карточек) на принтер или в PDF
#pragma once
#include "ui.h"

struct PrintDoc {
    std::wstring title;      // заголовок на первой странице
    std::wstring subtitle;   // строка под заголовком (группа, дисциплина ...)
    std::vector<Column> cols;
    std::vector<Row> rows;
    std::vector<int> toneCols;   // колонки, окрашиваемые по Row::tone
    bool signatures = false;     // строки для подписей (для ведомости)
};

// Показывает стандартный диалог печати и печатает документ.
// Для сохранения в PDF выберите принтер «Microsoft Print to PDF».
bool PrintDocument(HWND owner, const PrintDoc& doc);

// Печать в уже открытый контекст принтера (используется и в тестах).
// outputFile — путь для вывода в файл (например, PDF) или nullptr.
bool RenderDocument(HDC dc, const PrintDoc& doc, const wchar_t* outputFile);

// Количество страниц, которое займёт документ на данном устройстве
int CountPages(HDC dc, const PrintDoc& doc);
