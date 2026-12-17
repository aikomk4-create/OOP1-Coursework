// ui.h — общие элементы интерфейса: цветовая тема, шрифты, рисование,
// плоские кнопки, таблица (ListView) и универсальная форма ввода данных.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include <functional>
#include <string>
#include <vector>

// ---------------------------------------------------------------- Цвета ----
namespace Theme {
constexpr COLORREF SidebarTop = RGB(30, 27, 75);
constexpr COLORREF SidebarBottom = RGB(55, 48, 140);
constexpr COLORREF Accent = RGB(79, 70, 229);
constexpr COLORREF AccentHover = RGB(67, 56, 202);
constexpr COLORREF AccentSoft = RGB(238, 242, 255);
constexpr COLORREF Bg = RGB(244, 246, 251);
constexpr COLORREF Card = RGB(255, 255, 255);
constexpr COLORREF Border = RGB(226, 230, 238);
constexpr COLORREF Text = RGB(17, 24, 39);
constexpr COLORREF Muted = RGB(107, 114, 128);
constexpr COLORREF RowAlt = RGB(248, 249, 252);
constexpr COLORREF Good = RGB(22, 163, 74);
constexpr COLORREF Ok = RGB(37, 99, 235);
constexpr COLORREF Warn = RGB(217, 119, 6);
constexpr COLORREF Bad = RGB(220, 38, 38);
}  // namespace Theme

COLORREF ToneColor(int tone);
COLORREF Mix(COLORREF a, COLORREF b, double t);  // смешивание цветов

// ------------------------------------------------------- Масштаб (DPI) ----
extern int g_dpi;
inline int S(int v) { return MulDiv(v, g_dpi, 96); }
extern HINSTANCE g_hInst;

// ---------------------------------------------------------------- Шрифты ---
struct Fonts {
    HFONT normal, bold, note, smallBold, title, h2, big, icon, iconLarge;
};
extern Fonts g_fonts;
extern int g_editH;  // высота однострочного поля ввода

void InitUi(HINSTANCE hInst);
void ShutdownUi();

// ------------------------------------------------------ Рисование (GDI+) ---
void FillRoundRect(HDC dc, const RECT& rc, int radius, COLORREF fill, COLORREF border = CLR_NONE, BYTE alpha = 255);
void FillCircle(HDC dc, int cx, int cy, int r, COLORREF fill);
void DrawTextIn(HDC dc, const std::wstring& s, RECT rc, HFONT f, COLORREF c,
                UINT fmt = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
int TextWidth(HFONT f, const std::wstring& s);
std::wstring GetText(HWND h);
bool ContainsCI(const std::wstring& hay, const std::wstring& needle);
HICON MakeAppIcon(int size);

// Двойная буферизация для WM_PAINT
struct PaintBuffer {
    HWND hwnd; PAINTSTRUCT ps; HDC wndDC, dc; HBITMAP bmp, oldBmp; RECT rc;
    explicit PaintBuffer(HWND h);
    ~PaintBuffer();
};

// --------------------------------------------------------- Плоская кнопка --
enum BtnStyle { BTN_PRIMARY, BTN_SECONDARY, BTN_DANGER };
HWND CreateFlatButton(HWND parent, int id, const wchar_t* text, wchar_t icon, BtnStyle style, COLORREF parentBg);

// Поле ввода в скруглённой рамке (рамку рисует родительское окно)
HWND CreateBoxedEdit(HWND parent, int id, DWORD extraStyle = 0);
void PlaceBoxedEdit(HWND edit, const RECT& box, int leftPad = 12);

HWND CreateCombo(HWND parent, int id, bool editable = false);
// Размещает выпадающий список по центру полосы высотой boxH
void PlaceCombo(HWND cb, int x, int top, int w, int boxH);
// Обработка WM_MEASUREITEM / WM_DRAWITEM для списков (вызывать из окна-родителя)
bool HandleComboOwnerDraw(UINT msg, LPARAM l, LRESULT& result);

// ---------------------------------------------------------------- Таблица --
struct Column { std::wstring title; int width; int fmt = LVCFMT_LEFT; };
struct Row { int id = 0; std::vector<std::wstring> cells; int tone = 0; };

class Table {
public:
    HWND hwnd = nullptr;
    std::vector<int> toneCols;  // колонки, окрашиваемые по Row::tone
    std::function<void()> onActivate;  // двойной щелчок / Enter
    std::function<void()> onDelete;    // клавиша Delete

    void Create(HWND parent, int id);
    void SetColumns(const std::vector<Column>& cols);
    void SetRows(std::vector<Row> rows);
    void Move(const RECT& rc);
    int SelectedId() const;
    int Count() const { return (int)rows_.size(); }
    const std::vector<Row>& Rows() const { return rows_; }
    const std::vector<Column>& Columns() const { return cols_; }
    bool HandleNotify(NMHDR* nm, LRESULT& result);

private:
    std::vector<Row> rows_;
    std::vector<Column> cols_;
    int sortCol_ = -1;
    bool sortAsc_ = true;
    void Sort();
    void UpdateSortArrows();
    void FitColumns();
};

// ----------------------------------------------------------- Форма ввода ---
enum FieldKind { FK_TEXT, FK_NUMBER, FK_COMBO, FK_COMBO_EDIT, FK_DATE, FK_PASSWORD };
struct Field {
    std::wstring label;
    FieldKind kind = FK_TEXT;
    std::wstring value;                // текст / выбранное значение / дата ГГГГ-ММ-ДД
    std::vector<std::wstring> options; // варианты для списков
    int sel = -1;                      // индекс выбранного варианта
    HWND ctl = nullptr;
};
using Validator = std::function<std::wstring(std::vector<Field>&)>;

// Показывает модальную форму. Возвращает true, если нажато «Сохранить».
// owner может быть nullptr — тогда форма центрируется на экране.
bool RunForm(HWND owner, const std::wstring& title, const std::wstring& subtitle,
             std::vector<Field>& fields, Validator validate, const wchar_t* okText = L"Сохранить");

// Модальный цикл сообщений для произвольного окна
void RunModalLoop(HWND owner, HWND wnd, const bool& done);
