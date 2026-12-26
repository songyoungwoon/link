# LINK 음성채팅 · 첫 버전

같은 `link-game` 서버에 접속한 PC와 Quest 사용자가 선택해서 참여하는 음성채팅입니다. 마이크는 기본적으로 꺼져 있으며 월드 Script에는 마이크나 음성 패킷 API를 제공하지 않습니다.

## 두 사람으로 시험하기

1. 최신 LINK Game 서버를 실행합니다. 이전 서버가 실행 중이라면 `Ctrl+C`로 캐릭터를 저장하고 `LINK_GAME_SERVER_START.cmd`로 다시 시작합니다.
2. 최신 Windows LINK Browser와 Quest APK에서 같은 게임 주소로 접속합니다. 다른 두 기기에서는 각각 별도 캐릭터가 생성됩니다.
3. PC에서는 오른쪽 위 메뉴의 **음성채팅 참여**, Quest에서는 오른쪽 스틱을 눌러 브라우저 패널의 **Join voice**를 선택합니다.
4. Quest의 마이크 권한 요청을 허용합니다. Windows는 시스템 기본 입력·출력 장치를 사용하며 운영체제의 데스크톱 앱 마이크 접근이 허용되어 있어야 합니다.
5. 양쪽에서 음성 참여를 켜고 대화합니다. **Mute mic / Unmute mic** 또는 PC 메뉴에서 자신의 마이크를 끄고 켭니다. **Leave voice**로 음성 연결만 종료할 수 있습니다.

브라우저 포커스를 잃거나 Quest가 일시 정지되면 마이크 전송을 멈춥니다. 월드를 나가거나 Home으로 이동하면 음성 연결도 종료합니다. 첫 버전은 같은 방 전체 대화이며 거리·방향 기반 공간 음성, 개인별 차단·음량, 파티 채널은 후속 기능입니다. 앱 자체 에코 제거·잡음 억제 품질은 아직 검증하지 않았으므로 첫 PC 시험에는 헤드폰을 권합니다.

## 연결 범위

먼저 같은 LAN에서 PC와 Quest의 두 사람 대화를 확인합니다. 게임의 TCP 8002 포트는 참가자 인증과 WebRTC 연결 정보 교환에 사용합니다. 실제 음성은 별도의 WebRTC 미디어 경로를 사용하므로 기존 게임 접속 성공만으로 외부망 음성 연결까지 보장되지는 않습니다. NAT 환경에 따라 STUN과 TURN 설정이 필요합니다. 서버 환경변수와 정확한 규격은 형제 저장소의 `link-game/docs/voice.md`를 참고하세요.

음성 내용은 게임 데이터베이스에 저장하지 않습니다. 미디어는 기존 라이브러리의 DTLS-SRTP로 전송하고, 현재 LINK 시그널링은 알파의 기존 평문 연결을 사용합니다. 보호된 시그널링과 공개 서비스 운영은 후속 작업입니다.

## 빌드와 검증

Windows와 Quest 빌드는 기본적으로 고정 버전 libdatachannel, Opus, miniaudio, Mbed TLS 및 관련 의존성을 소스에 포함합니다. 출처는 각 `third_party/*/LINK_UPSTREAM.json`, 재배포 고지는 `licenses/voice` 또는 APK의 `assets/licenses/voice`에 있습니다. `-DLINK_VOICE=OFF`로 음성 없이 빌드할 수도 있습니다.

```powershell
python native/tests/voice_integration.py --probe build/native/Release/link_voice_probe.exe --server ../link-game/server/asterfall.py --worlds ../link-game/worlds --output build/native/voice-qa/report.json
```

통합 검사는 임시 서버와 SQLite를 사용합니다. 두 네이티브 클라이언트가 실제 ICE·DTLS-SRTP·Opus 경로로 합성 PCM을 주고받아 복호화·디코딩·재생 버퍼, 음소거, 포커스, 퇴장·새 세션 재참여를 확인합니다. 실제 마이크를 열지 않으며 물리 Quest의 마이크·스피커·착용감이나 외부 NAT 품질을 대신 검증하지 않습니다.
