# Shepard PC Monitor — установщик клиента

Сборка MSI-инсталятора (WiX v6, self-contained `win-x64`, .NET на целевой машине не нужен).

## Требования для сборки

- Windows
- .NET SDK 9+ (`dotnet --info`)
- Доступ в интернет при первой сборке (скачивается локальный dotnet tool `wix` версии 6.0.1)

## Сборка

Из корня репозитория:

```powershell
powershell -ExecutionPolicy Bypass -File client/installer/build-installer.ps1
```

С указанием версии:

```powershell
powershell -ExecutionPolicy Bypass -File client/installer/build-installer.ps1 -Version 1.2.3
```

Результат: `artifacts/installer/ShepardPCMonitor.Client-<версия>-win-x64.msi`.

## Установка

Инсталлятор per-user (без прав администратора), ставит в
`%LOCALAPPDATA%\Programs\ShepardPCMonitor` и создаёт ярлыки в меню «Пуск» и на рабочем столе.

Запуск: двойной клик по MSI, либо:

```powershell
msiexec /i "artifacts\installer\ShepardPCMonitor.Client-1.0.0-win-x64.msi"
```

Тихая установка/удаление:

```powershell
msiexec /i "...\ShepardPCMonitor.Client-1.0.0-win-x64.msi" /qn
msiexec /x "...\ShepardPCMonitor.Client-1.0.0-win-x64.msi" /qn
```

## Примечания

- Публикация выполняется как self-contained (`PublishSingleFile=false`), поэтому рядом с exe
  лежат runtime-файлы — это намеренно для надёжной работы WPF/WinForms.
- Версия MSI берётся из параметра `-Version` (формат `Major.Minor.Build`).
- `UpgradeCode` фиксирован в `client/installer/ShepardPCMonitor.Client.wxs`; не меняйте его,
  иначе обновление поверх старой версии перестанет работать.
