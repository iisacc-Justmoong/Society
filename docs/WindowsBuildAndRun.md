# Society: Windows 빌드 및 실행

이 문서는 아래에 명시한 과거 Qt·LVRS 기반 소스의 Windows 기록이다. 명령과
설치 절차는 당시 상태를 보존하며 현재 제품의 빌드·업데이트 지침이 아니다.
현재 앱 관리와 직접 증분 업데이트는 [불변 업데이트 규칙](UpdatePolicy.md)을 따른다.

Society 저장소·동기화·dashboard와 Windows 파일 관리자 드라이브를 제공하는 LVRS/Qt Quick 제품이다.

검증 기록 갱신: `2026-10-19T22:13:55+09:00`. 소스 기준 commit: `502de0dc5f4c429312d2981335ee233114a0de0a`.

## 현재 검증 상태

실행 미완료이다. 선행 의존성 `iiSocietySync`, `iiSocietyHelper`, `iiAcountManager`, `iiSocietyGeneration`, `LVRS`, `iiSocietyContainer`, `iiSocietyMonitor`, `iiPhotoLibrary`의 검증된 Windows 설치가 준비되지 않아 이번 작업에서는 제품/SDK 구성·빌드·실행을 진행하지 않았다.

## 이 프로젝트의 의존성과 실행 범위

선행 workspace SDK는 다음과 같다. 각각의 Windows 지침에 따라 실행 검증과 설치를 완료한 뒤 진행한다.

- [LVRS](../../../SDK/LVRS/docs/WindowsBuildAndRun.md)
- [iiFileProvider](../../../SDK/iiFileProvider/docs/WindowsBuildAndRun.md)
- [iiAcountManager](../../../SDK/iiAcountManager/docs/WindowsBuildAndRun.md)
- [iiCalendar](../../../SDK/iiCalendar/docs/WindowsBuildAndRun.md)
- [iiPhotoLibrary](../../../SDK/iiPhotoLibrary/docs/WindowsBuildAndRun.md)
- [iiServerHost](../../../SDK/iiServerHost/docs/WindowsBuildAndRun.md)
- [iiSocietyContainer](../../../SDK/iiSocietyContainer/docs/WindowsBuildAndRun.md)
- [iiSocietyHelper](../../../SDK/iiSocietyHelper/docs/WindowsBuildAndRun.md)
- [iiSocietySync](../../../SDK/iiSocietySync/docs/WindowsBuildAndRun.md)
- [iiSocietyMonitor](../../../SDK/iiSocietyMonitor/docs/WindowsBuildAndRun.md)
- [iiSocietyGeneration](../../../SDK/iiSocietyGeneration/docs/WindowsBuildAndRun.md)

- Windows 구성은 LVRS, iiFileProvider, iiAcountManager Quick, iiCalendar, iiPhotoLibrary, iiServerHost, iiSocietyContainer Gui/Maintenance, iiSocietyHelper, iiSocietySync, iiSocietyMonitor 및 iiSocietyGeneration이 필요하다.
- 설치된 `SocietyContainerDaemon.exe`가 CMake에서 검색되어야 한다. Qt 6.8.3 EXACT 및 Windows Dokan runtime도 해당 기능에 필요하다.
- 실제 드라이브 마운트는 Dokan kernel driver가 필요하다. 현재 머신의 개발 SDK 설치만으로 마운트 성공을 주장하지 않는다.

프로젝트별 Windows 조건은 다음과 같다.

- 다른 플랫폼 전용 CMake 분기의 SDK 목록을 Windows의 필수 직접 의존성으로 옮기지 않는다. 선택적 도구·기능의 runtime 의존성은 해당 기능 사용 전에 확인한다.
- 현재는 선행 SDK 실패로 주 앱·daemon·Dokan 마운트 실행을 완료하지 못한 상태이다.

## 환경 준비

PowerShell에서 이 프로젝트 루트로 이동한 뒤 순서대로 실행한다. workspace 배치는 `Workspace/SDK/<이름>` 또는 `Workspace/Product/<이름>`을 전제로 한다.

검증 도구는 MSVC 19.51 x64, Windows SDK 10.0.28000, CMake 4.4.4, Ninja 1.13.2이다. 개발 shell은 빌드 재현을 위해 Python 3.14.8을 선택하며 시스템 기본 Python 3.15.0과 구분한다.

```powershell
$ErrorActionPreference = 'Stop'
$project = (Get-Location).Path
$workspace = (Resolve-Path -LiteralPath '../..').Path
. (Join-Path $workspace 'Tools/Enter-DevEnvironment.ps1')
Set-Location -LiteralPath $project
$python = (Join-Path $workspace 'Tools/Python314/tools/python.exe').Replace('\', '/')
$toolchain = (Join-Path $workspace 'Tools/vcpkg/scripts/buildsystems/vcpkg.cmake').Replace('\', '/')
$msvcInclude = (Join-Path $workspace 'Tools/WindowsMsvcPrefix.cmake').Replace('\', '/')
$prefix = (Join-Path $env:USERPROFILE '.local/Product/Society').Replace('\', '/')
```

`Enter-DevEnvironment.ps1`은 Qt MSVC kit, vcpkg, 설치된 SDK의 검색 경로와 UTF-8 설정을 준비한다. `CMAKE_PREFIX_PATH`의 디렉터리 존재만으로 의존성 검증을 대신하지 않는다. 선행 SDK의 실행 검사와 설치를 먼저 완료해야 한다.

## 구성과 빌드

다음은 선행 의존성을 복구한 뒤 실행할 절차이다. 현재 이 프로젝트에서 성공한 명령이라는 의미는 아니다. 버전 EXACT 요구도 함께 확인한다.

```powershell
$configure = @(
    '-S', '.', '-B', 'build', '-G', 'Ninja'
    '-DCMAKE_BUILD_TYPE=Release'
    '-DCMAKE_C_COMPILER=cl.exe'
    '-DCMAKE_CXX_COMPILER=cl.exe'
    "-DCMAKE_INSTALL_PREFIX=$prefix"
    "-DCMAKE_PREFIX_PATH=$env:CMAKE_PREFIX_PATH"
    "-DCMAKE_TOOLCHAIN_FILE=$toolchain"
    '-DVCPKG_TARGET_TRIPLET=x64-windows'
    "-DCMAKE_PROJECT_INCLUDE=$msvcInclude"
    "-DPython3_EXECUTABLE=$python"
    "-DPython_EXECUTABLE=$python"
    '-DQt6_DIR=C:/Qt/6.8.3/msvc2022_64/lib/cmake/Qt6'
    '-DBUILD_TESTING=ON'
)
& cmake @configure
if ($LASTEXITCODE -ne 0) { throw 'CMake 구성 실패' }
& $python (Join-Path $workspace 'Tools/Configure-WindowsNinja.py') (Join-Path $project 'build')
if ($LASTEXITCODE -ne 0) { throw 'Ninja MSVC 의존성 설정 실패' }
cmake --build build --config Release --parallel 4
if ($LASTEXITCODE -ne 0) { throw '빌드 실패' }
```

모든 생성 파일은 이 프로젝트의 `build/` 아래에 둔다. 기존 캐시가 다른 compiler 또는 generator를 사용한다면 같은 구성 인수에 `--fresh`를 추가하여 다시 구성한다. MSVC 키트와 MinGW 또는 Debug/Release 라이브러리를 혼합하지 않는다.

`WindowsMsvcPrefix.cmake`와 `Configure-WindowsNinja.py`는 MSVC include 출력 언어를 Ninja에 맞추고 UTF-8 실행 manifest를 적용한다. 빌드 병렬도는 4로 제한하며 실행 검사는 직렬로 수행한다.

## 실행과 확인

계정·파일·동기화·daemon·Qt Quick UI 및 주 앱 시작을 검증하도록 구성한다.

```powershell
$dllDirectories = @(Get-ChildItem -LiteralPath build -Recurse -Filter '*.dll' -File |
    Select-Object -ExpandProperty DirectoryName | Sort-Object -Unique)
$env:PATH = (@($dllDirectories) + @($env:PATH)) -join ';'
$env:QSG_RENDER_LOOP = 'basic'
ctest --test-dir build -C Release --output-on-failure --parallel 1 --no-tests=error
if ($LASTEXITCODE -ne 0) { throw '전체 실행 검사 실패' }
```

현재 선행 의존성이 해결되지 않아 이 빌드의 CTest 목록은 생성되지 않았다. 성공적으로 구성한 뒤 `ctest --test-dir build -N`으로 테스트 등록을 확인한다. 테스트 0개는 실행 성공으로 처리하지 않는다.

전체 테스트가 성공하면 Windows 데스크톱에서 주 앱을 실행한다. offscreen 환경을 앱에 강제로 적용하지 않는다.

```powershell
Remove-Item Env:QT_QPA_PLATFORM -ErrorAction SilentlyContinue
& .\build\bin\Society.exe
```

주 창 표시·종료뿐 아니라 제품의 핵심 기능도 실제 데이터와 장치로 확인해야 한다. 현재 문서의 미검증 상태는 이 명령만 제시하여 해소되지 않는다.

## 설치와 배포 범위

현재 제품 CMake에는 Windows 제품 install rule이 없다. 위 `build/bin` 실행은 개발 환경의 Qt·SDK DLL 검색 경로를 사용하는 절차이다. `cmake --install`의 종료 코드만으로 제품 설치 성공을 판정할 수 없다.

독립 배포본을 만들 때는 주 실행 파일, daemon·보조 실행 파일, Qt QML module/plugin, workspace SDK 및 제3자 DLL의 전체 의존성을 수집하고 개발 PATH 없이 설치 위치에서 다시 실행해야 한다. 현재는 선행 SDK 실행이 막혀 해당 배포·설치 검증을 완료하지 않았다.

## 검증 근거

- 빌드 정의: [CMakeLists.txt](../CMakeLists.txt)와 프로젝트 테스트 등록이다.
- 이번 실행 결과: [runtime-verification.json](../../../build/maintenance/20261019-215501-windows-guides/runtime-verification.json)이다.
- 프로젝트별 실행 로그와 JUnit은 같은 검증 디렉터리에 보관한다. 로그의 종료 코드, 실패·skip 목록과 실제 실행 범위를 함께 확인한다.

---

수정: Codex (GPT-6) · 2026-12-13 22:04 KST · 보존된 Windows 기록을 과거 소스와 검증 상태에 한정

## 작성·변경 기록
- 변경: Codex | 2026-12-13T22:04:54+09:00 | 보존된 Windows 기록을 과거 소스와 검증 상태에 한정.
