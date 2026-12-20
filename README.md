# Подгорает

Недельный календарь дедлайнов. Работает локально, без аккаунта и интернета. Задачи сохраняются автоматически.

## Как скачать и запустить

- **macOS 26+ на Apple Silicon (M1 и новее).** Готовые сборки размещаются в разделе [Releases](https://github.com/makushkinaam/Project-cpp/releases). Если у вас есть `Podgoraet-macOS-arm64.zip`, распакуйте его и откройте `Podgoraet.app`. Qt уже включён в архив. Собрать приложение самостоятельно можно по инструкции ниже.
- **Исходники.** На странице репозитория на GitHub нажмите **Code → Download ZIP**. Для запуска на Windows соберите проект по инструкции ниже.

## Как пользоваться

1. Нажмите **«Добавить дедлайн»** и укажите название, дату, время и цвет. Время можно набрать как `09:35` или `0935`. Если нужен срок начала, включите **«Начать за N дней»**.
2. Перетаскивайте карточку между днями или вверх и вниз по шкале времени. Последний перенос отменяется сочетанием **Cmd+Z** на Mac или **Ctrl+Z** на Windows.
3. Откройте редактирование двойным щелчком. Галочка отмечает задачу сданной, кнопка **×** удаляет её после подтверждения.
4. **«Сжать часы»** даёт обзор всей недели. **«Виджет»** показывает полосы от сегодняшнего дня до ближайших дедлайнов.

На пустом календаре можно нажать **«Загрузить пример»**.

## Сборка из исходников

Понадобятся CMake 3.21+, Qt 6.5+ с Widgets и русскими переводами, а также компилятор C++17. Запускайте команды из папки с `CMakeLists.txt` и замените путь к Qt на свой.

**macOS** с Xcode Command Line Tools

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$HOME/Qt/6.12.1/macos"
cmake --build build --parallel
open build/Podgoraet.app
```

**Windows** с Visual Studio 2022 и комплектом Qt для MSVC x64

```powershell
$qtPath = "C:/Qt/6.12.1/msvc2022_64"
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="$qtPath"
cmake --build build --config Release --parallel
& "$qtPath/bin/windeployqt.exe" --release .\build\Release\Podgoraet.exe
.\build\Release\Podgoraet.exe
```

Сборка проверена на macOS 26.5.2 с Apple Silicon. Сборка на Windows пока не проверялась.
