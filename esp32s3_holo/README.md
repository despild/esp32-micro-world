# 로키 홀로아바타

0.85인치 128×128 LCD와 빔스플리터 큐브용 ESP32-S3 펌웨어입니다. 카메라는 한자리에 있고 로키가 스스로 움직입니다. 쉴 때는 양팔을 내려 두고, 바닥을 더듬거나 한 손을 짚고 몸을 기울이거나 두 손을 모아 비빕니다. 전원만 연결하면 보드가 실시간으로 관절과 조명을 계산합니다.

[보드에서 캡처한 훌라춤](verification/rocky-hula.gif) · [큐브에서 보이는 방향으로 만든 38초 동작 예시](./preview.gif)

훌라춤을 출 때 로키는 세 발을 바닥에 짚고 좌우로 체중을 옮깁니다. 앞쪽 두 손이 약간의 시차를 두고 물결을 그립니다. 그레이스에게 손을 내미는 주먹 인사, 양손을 활짝 들어 흔드는 재즈 핸즈, 투명한 벽을 톡톡 두드리고 대답을 기다리는 동작도 128×128 화면에 맞춰 만들었습니다. [영화의 첫 만남 장면](https://www.youtube.com/watch?v=t3GaBssOgv8) · [촬영 대본](https://roar-assets-auto.rbl.ms/files/114593/Project-Hail-Mary-Final-Shooting-Script.pdf)

자동 재생은 총 16가지 중 직전 네 동작을 제외하고 오래 쉬었던 동작을 더 자주 고릅니다. 부팅할 때마다 행동 순서, 속도, 쉬는 시간, 착지 위치가 달라집니다.

## 펌웨어 설치

[4MB 전체 이미지](firmware/rocky-holo-4mb.bin)는 ESP32-S3FH4R2와 아래 LCD 배선에 맞춘 펌웨어입니다. esptool 5가 설치된 PC에서 이 폴더를 열고 보드의 포트를 지정하세요. 전체 이미지를 기록하면 기존 플래시 내용이 교체됩니다.

```powershell
python -m esptool --chip esp32s3 --port COM3 write-flash 0x0 firmware/rocky-holo-4mb.bin
```

이 프로젝트의 부트로더와 파티션이 이미 설치된 보드는 [앱 바이너리](firmware/rocky-holo-app.bin)를 `0x10000`에 기록해 업데이트할 수 있습니다. [보드에서 읽은 동작별 장면](verification/rocky-actions.png) · [실물 검증 기록](verification/device.json)

## 큐브에서 보기

화면에는 로키만 그리고 나머지 픽셀은 검게 유지합니다. 사진의 반사 방향에 맞춰 LCD에 출력할 때 좌우를 뒤집습니다.

| BOOT 버튼 | 동작 |
| --- | --- |
| 짧게 눌렀다 놓기 | 첫 입력은 훌라춤. 이후 누를 때마다 아래 순서로 한 동작씩 재생 |
| 0.85초 이상 누르기 | 누르고 있는 동안 밝기가 한 단계 바뀝니다. 네 단계가 순환하며 다음 변경은 손을 뗐다가 다시 길게 누르면 됩니다. |
| 입력 없이 두기 | 선택한 동작이 끝나고 잠깐 쉬면 자동 재생을 이어 갑니다. 다음 짧은 입력은 지난 수동 선택의 다음 순서입니다. |

수동 순서는 훌라춤 → 주먹 인사 → 재즈 핸즈 → 벽 두드리기 → 바닥 탐색 → 귀 기울이기 → 양손 비비기 → 한 손 짚기 → 발 구르기 → 숙여 인사하기 → 움츠리기 → 손 흔들기 → 옆걸음 → 방향 전환 → 점프 → 연속 점프 → 훌라춤입니다.

검은 화면에서 네모난 빛이 남다가 백라이트를 끄면 사라지는 경우, 밝기를 낮추면 도움이 됩니다. 백라이트를 꺼도 보이는 USB 금속이나 보드 가장자리는 LCD 바깥만 무광 검은 종이로 가려 보세요. 큐브 뒤 사물에 은은한 빛을 주고 보드 쪽 직사광을 줄이면 반사상과 뒤쪽 풍경을 함께 보기 쉽습니다. [광로 설명](https://www.hsm.ox.ac.uk/files/peppersghosthowitworkssmallfilepdf)

## 모델

펌웨어는 프로젝트 헤일메리의 로키 스테츄를 바탕으로 만든 메시와 노멀 맵을 내장합니다. 제작자가 조립한 자세를 기준으로 표면을 2,400개 삼각형으로 단순화하고 다섯 팔다리에 관절을 잡았습니다. 변환 데이터를 다시 만들 때는 원본 모델을 `3d char/rocky-statue-figure-files/statue_unsupported/statue_unsupported.stl`에 놓습니다.

원본 표면 67,200곳의 법선(표면 방향)을 작은 노멀 맵에 저장했습니다. 로키가 몸을 돌릴 때 이 값으로 바위 굴곡의 밝기를 다시 계산합니다. 모델 데이터를 새로 만들려면 Blender 4.4에서 `tools/export_rocky.py`와 `tools/bake_detail.py`를 차례대로 실행하세요.

## 빌드

Arduino CLI와 Espressif의 Arduino ESP32 코어 3.x가 필요합니다. 실물에 올린 바이너리는 코어 3.1.1로 빌드했습니다. 이 폴더에서 PowerShell로 실행하세요.

```powershell
.\tools\build.ps1
```

산출물은 `build/firmware/`에 생성됩니다. 4MB 플래시, 2MB QSPI PSRAM, USB Serial/JTAG 설정으로 빌드합니다. Arduino IDE에서는 `HoloAvatar/HoloAvatar.ino`를 열 수 있습니다. 컴파일에는 이미 변환된 모델을 사용합니다.

연결된 보드에서 확인한 LCD 배선은 SCLK 40, MOSI 39, CS 41, DC 42, RESET 38, 백라이트 14입니다. [0.85-SD 보드 핀 배치](https://spotpear.com/index.php/wiki/ESP32-S3-0.85-inch-LCD-Display-Screen-LVGL-SD.html)

직접 빌드한 전체 이미지는 `build/firmware/HoloAvatar.ino.merged.bin`입니다. 보드 검증은 pyserial과 Pillow를 설치한 뒤 `python tools/check_device.py COM3 --out build/verification`으로 실행합니다.

## USB 조작

115200 baud 시리얼 모니터에서 아래 문자 하나씩 보내면 됩니다.

| 문자 | 동작 |
| --- | --- |
| `a` / `b` / `d` | 로키 / 검은 화면 / 백라이트 꺼짐 |
| `l` | 다음 밝기 |
| `n` | 버튼을 짧게 누른 것처럼 다음 동작 재생 |
| `m` / `r` | 좌우 반전 전환 / 90도 회전 |
| `?` | 현재 모드, 누적 프레임, 최근 3D 연산 시간, 행동 이름과 순번, 공중 여부 |
| `f` | 확인용 프레임버퍼 출력. 한 줄 헤더 뒤에 RGB565 리틀엔디언 32,768바이트가 이어집니다. |
