# LINK Browser · Quest 직접 설치

Quest용 LINK는 헤드셋에서 C++ Runtime과 OpenXR·OpenGL ES 3 렌더러를 실행하는 Android 앱입니다. 홈 패널·가상 키보드에서 `link://` 주소를 열고, 같은 Element·Script·Style 월드와 LINK TCP 서버에 접속합니다. 설치 후 렌더링에 PC나 Air Link를 사용하지 않습니다. 원격 서버를 운영하는 PC는 별도로 켜져 있어야 합니다.

이 APK는 Quest 3를 우선 검증하는 개발용 알파입니다. 패키지 ID는 `org.link.browser`, CPU는 `arm64-v8a`, 최소 Android API는 29, 빌드 대상은 API 34입니다. 스토어 제출용 패키징은 별도 단계입니다. 기기 선언은 Quest 2·Pro·3·3S를 포함하지만 각 기기의 성능과 동작이 검증됐다는 뜻은 아닙니다.

## APK 빌드

Windows의 Android Studio SDK Manager에서 다음 도구를 준비합니다. 이미 설치된 도구만 사용하며 실행기가 SDK를 다운로드하거나 시스템 설정을 변경하지 않습니다.

| 도구 | 기본 버전 |
| --- | --- |
| JDK | Android Studio의 `jbr`, JDK 17 이상 |
| Android SDK Platform | 34 |
| Android SDK Build-Tools | 35.0.0 |
| Android NDK | 27.0.12077973 |
| Android SDK CMake | 3.22.1 |
| Android SDK Platform-Tools | `adb` 포함 |

APK 빌드와 USB 설치 도구는 개발용 PowerShell 스크립트로 `scripts/`에 보관합니다. 저장소 루트에서 실행합니다.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build-quest.ps1
```

결과는 `build/quest/LINK-Quest-debug.apk`이며 같은 폴더에 SHA-256과 `build-info.json`이 생성됩니다. 처음 빌드할 때 `build/quest/signing/debug.keystore`에 개발용 서명 키를 만듭니다. `build/` 전체는 Git에서 제외됩니다. 동일한 앱을 계속 업데이트하려면 이 로컬 키를 보존하세요. 실행기는 기존 앱을 삭제하지 않습니다.

SDK 위치가 다른 경우에는 명시할 수 있습니다.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build-quest.ps1 -SdkRoot C:\Android\Sdk -JdkRoot "C:\Program Files\Android\Android Studio\jbr"
```

실행기는 SDK의 CMake·Ninja·Clang으로 네이티브 코드를 빌드하고, `javac`·D8·AAPT2로 Java와 자산을 패키징합니다. Gradle이나 외부 Gradle 플러그인을 다운로드하지 않습니다. 한글 경로의 Windows 프로젝트도 빌드할 수 있도록 소스와 패키징 작업을 시스템 임시 폴더의 ASCII 경로에서 수행합니다. 원본 저장소의 파일은 이동하지 않습니다.

APK에는 모든 기본 `native/worlds` 월드와 필요한 자산·라이선스가 들어갑니다. `assets/worlds.index`로 중첩된 자산 목록을 전달하고 앱 내부 저장소에 설치합니다. `liblink_quest.so`와 `libc++_shared.so`는 비압축 상태로 포함되며 `zipalign -P 16` 정렬 후 APK v2/v3 서명과 정렬을 검증합니다. [Android의 APK 정렬 안내](https://developer.android.com/tools/zipalign)와 [서명 도구 안내](https://developer.android.com/tools/apksigner)를 따릅니다.

## Quest 준비와 설치

현재 Android 앱은 바닥 기준 OpenXR STAGE 공간을 사용하므로 헤드셋의 경계·바닥 높이를 먼저 설정합니다. 기기에 설치한 뒤에는 PC의 Link/Air Link 세션 없이 앱을 실행합니다.

1. Meta의 개발자 기기 설정 안내에 따라 Quest의 Developer Mode를 켭니다.
2. 데이터 전송이 가능한 USB 케이블로 PC와 연결합니다.
3. 헤드셋을 착용해 **USB 디버깅 허용** 안내를 승인합니다. Windows에서 ADB 연결이 보이지 않으면 Meta의 ADB 드라이버 안내를 확인합니다.
4. 아래 실행기로 APK를 설치하고 시작합니다.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\install-quest.ps1 -Launch
```

설치기에는 연결된 온라인·승인된 ADB 기기가 정확히 한 대 있어야 합니다. 여러 기기가 연결돼 있다면 Quest의 일련번호를 지정합니다.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\install-quest.ps1 -Serial YOUR_QUEST_SERIAL -Launch
```

기기가 없거나 `unauthorized`이면 설치를 진행하지 않습니다. USB 충전·파일 전송 또는 Air Link 연결만으로 ADB 디버깅이 승인된 것은 아닙니다. [Meta의 기기 설정](https://developers.meta.com/vr/documentation/native/android/mobile-device-setup/)과 [ADB 문제 해결](https://developers.meta.com/vr/documentation/native/android/ts-adb/)을 참고하세요.

설치 후에는 헤드셋의 앱 목록에서 **Unknown Sources / 알 수 없는 출처 → LINK Browser**를 실행합니다. USB 케이블은 앱 업데이트와 진단에 사용하며, 설치된 앱을 실행하는 동안 계속 연결할 필요는 없습니다.

## 조작

| Quest Touch 입력 | 동작 |
| --- | --- |
| 컨트롤러 광선 + 트리거 | 홈 버튼·주소·가상 키보드·월드 요소 선택 |
| 왼쪽 스틱 | 월드 이동 |
| 오른쪽 스틱 좌우 | 스냅 회전 |
| 오른쪽 스틱 누르기 | 브라우저 패널 열기 |
| X / A | 현재 자세 기준 재중앙 정렬 |
| Y | 지원하는 게임의 스테이터스·인벤토리 |
| 왼쪽 스틱 누르기 | 지원하는 게임의 마법 선택 순환 |
| 오른쪽 트리거 | 지원하는 게임에서 선택한 마법 시전 |
| B | 브라우저 패널 또는 이전 화면 |
| 패널의 Exit VR | 앱 종료 |

브라우저 패널이 열려 있거나 OpenXR 포커스·추적이 없는 동안 월드의 이동·전투 입력은 차단됩니다. 기기 시스템 메뉴의 제어는 Horizon OS에 맡깁니다.

## 원격 서버 접속

Quest와 서버 PC를 같은 네트워크에 연결한 뒤, 서버 PC에서 LINK Game을 시작합니다.

```powershell
# link-game 폴더에서 실행
.\LINK_GAME_SERVER_START.cmd
```

Quest의 주소창에는 **서버 PC의 네트워크 IP**를 입력합니다. 예를 들어 PC 주소가 `192.168.0.10`이면 다음과 같습니다.

```text
link://192.168.0.10:8002/link-game
```

Quest에서 `127.0.0.1`은 헤드셋 자신입니다. 서버 PC의 방화벽에서 게임 서버의 TCP 포트가 허용돼 있어야 하며 서버는 접속 가능한 인터페이스에서 수신해야 합니다. 기존 LINK TCP 문서 전송과 공유 상태 연결을 사용합니다.

설치와 함께 특정 주소로 바로 시작할 수도 있습니다.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\install-quest.ps1 -Launch -Address link://192.168.0.10:8002/link-game
```

## 기기에서 확인할 순서

1. 앱을 열었을 때 VR 홈이 보이고, 고개 움직임과 양쪽 컨트롤러 광선이 따라오는지 확인합니다.
2. Room A·Room B·VR Room에서 버튼·이동·회전을 확인합니다.
3. 주소창과 가상 키보드로 원격 월드에 접속합니다.
4. LINK Game에서 다른 PC 플레이어와 같은 몬스터·마법·채집 상태를 보는지 확인합니다.
5. 홈으로 돌아오기, 재접속, 헤드셋 시스템 메뉴에서 복귀하기를 확인합니다.
6. 마법과 많은 오브젝트가 있는 장면에서 프레임 시간·발열·입력 지연·장시간 착용감을 확인합니다.

빌드·APK 서명·자산 검증은 실제 Quest 착용·OpenXR 런타임·컨트롤러·성능 검증과 별개입니다. Android 렌더러는 초기 GLES 구현이므로 Windows 렌더러와 모든 조명·재질·후처리가 동일하다는 보장은 없습니다. 지원 범위와 성능은 위 장면을 기기에서 검증하며 확장합니다.

로그를 수집하려면 Android SDK의 `adb`를 사용합니다.

```powershell
$questAdb = Join-Path $env:LOCALAPPDATA 'Android\Sdk\platform-tools\adb.exe'
& $questAdb logcat -s LINKQuest
```

Android 구성은 [Meta의 네이티브 앱 매니페스트](https://developers.meta.com/vr/documentation/native/android/mobile-native-manifest/)와 [Khronos OpenXR Android 예제 매니페스트](https://github.com/KhronosGroup/OpenXR-SDK-Source/blob/main/src/tests/hello_xr/AndroidManifest.xml)를 참고합니다. 앱에는 OpenXR 런타임 자체를 넣지 않으며 헤드셋에 설치된 런타임을 사용합니다.

## 현재 모바일 렌더링 범위와 자동 검사

GLES 3 백엔드는 기본 도형·사진·한글 텍스트·입자·GLB 메시와 CPU 스키닝 애니메이션, 기본 방향광·안개를 표시합니다. GLB 내부 재질 텍스처·노멀 맵·고급 PBR·HDR 환경광·그림자 맵은 현재 모바일 백엔드에 적용하지 않습니다. 초기 텍스처는 프레임마다 나누어 준비하고 장면 텍스처의 최대 할당을 96 MiB로 제한합니다.

CMake의 `link_decimal_portability` 검사는 NDK 숫자 변환 경계값과 2,000개 유한 비트 패턴의 반올림·로케일 분리를 확인합니다. Linux에서는 동일한 C 로케일 경로를 활성화합니다. 실제 Mesa GLES 환경의 화면·스키닝·입자·투명도·브라우저 패널 가림 방지 검사는 선택적으로 켭니다.

```sh
cmake -S . -B build/gles -DLINK_QUEST_RENDERER_TESTS=ON
cmake --build build/gles --target link_quest_renderer_tests link_number_tests
ctest --test-dir build/gles -R 'link_quest_gles_renderer|link_decimal_portability' --output-on-failure
```

이 Linux 검사는 EGL·GLES 헤더와 Mesa 라이브러리가 필요합니다. 자동 검사 결과는 Quest의 실제 OpenXR 세션·스테레오 영상·착용감 검증을 대신하지 않습니다.

완성된 APK의 설치 규약은 Python 표준 라이브러리만으로 확인할 수 있습니다. 이 검사는 네이티브 라이브러리가 실제 ZIP STORED 방식인지, ARM64 ELF의 16 KiB 정렬·NativeActivity 진입점·DEX·의존성 고지·월드 자산 일치 여부를 확인합니다. 서명과 ZIP 오프셋 정렬은 빌드 실행기가 Android 도구로 별도 검증합니다.

```powershell
python native/tests/quest_apk_integration.py --apk build/quest/LINK-Quest-debug.apk --worlds native/worlds --output build/quest/verification.json
```

## 눈높이와 게임 공격

Quest 앱은 월드에 입장할 때 현재 추적 기준에 대해 월드가 지정한 시작 눈높이를 한 번 맞춥니다. LINK Game의 시작 눈높이는 1.65m입니다. 이후 실제 고개 움직임과 숙이기는 1:1로 유지하고 눈·양쪽 컨트롤러·공격 광선에 같은 좌표 보정을 적용합니다. X/A 재중앙 정렬은 현재 플레이어의 가로 위치를 유지하면서 방향과 기준 눈높이를 다시 맞춥니다.

LINK Game 주문 팔레트는 시야 중앙 아래에 배치합니다. 배경판은 광선을 가로채지 않으며 주문 버튼은 계속 선택할 수 있습니다. 오른쪽 트리거는 선택한 마법을 시전하고, 검을 선택했으면 빈 공간에서도 휘두르기를 표시합니다. 근처 정면의 적에게 보내는 공격 요청은 서버가 거리·쿨다운·피해를 판정합니다.

## 마법 조준선

LINK Game에서 화염구·서리·번개를 선택하면 오른손 컨트롤러에서 조준선이 나오고, 끝의 원형 점이 예상 명중 위치를 표시합니다. 적의 현재 충돌 범위를 겨누면 붉은색으로 바뀝니다. 오른손을 움직여 조준하고 트리거로 발사합니다. PC 일반 모드에서는 시점을 맞춘 뒤 F 또는 클릭으로 발사합니다.

조준점은 서버가 받은 플레이어 위치·주문 사거리·몬스터 충돌체·지면을 기준으로 계산한 미리 보기입니다. 실제 피해는 서버가 판정하며 움직이는 적이나 통신 지연에 따라 결과가 달라질 수 있습니다. 현재 서버의 일반 건축물·나무 충돌은 마법에 적용되지 않으며 조준선도 이를 명중으로 표시하지 않습니다. 검·자기 치유·메뉴·추적 중단 상태에서는 마법 조준점을 숨깁니다. 머리 추적이나 손 움직임을 지연시키는 보정은 추가하지 않습니다.
