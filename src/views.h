// views.h — крупные элементы интерфейса: боковое меню, главная панель
// (дашборд), карточка студента, экспорт таблиц в CSV.
#pragma once
#include "ui.h"
#include "model.h"

extern Database g_db;  // единая база данных приложения (main.cpp)

constexpr int kNavCount = 5;
constexpr int IDC_NAV_BASE = 400;   // WM_COMMAND: IDC_NAV_BASE + номер раздела
constexpr int IDC_NAV_ABOUT = 420;     // WM_COMMAND: «О программе»
constexpr int IDC_NAV_USER = 421;      // WM_COMMAND: «Сменить пользователя»
constexpr int IDC_NAV_PASSWORD = 422;  // WM_COMMAND: «Сменить пароль»

void RegisterViewClasses();
HWND CreateSidebar(HWND parent);
void Sidebar_SetSelection(HWND sidebar, int index);
void Sidebar_SetRole(HWND sidebar, bool teacher);  // роль показывается внизу меню
HWND CreateDashboard(HWND parent);

// Модальная карточка студента со всеми итогами по дисциплинам
void ShowStudentCard(HWND owner, int studentId);

// Сохранение содержимого таблицы в CSV (открывается в Excel)
bool ExportTableCsv(HWND owner, const Table& table, const std::wstring& defaultName);
