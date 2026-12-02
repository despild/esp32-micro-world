# ESP32 Micro World

작은 OLED 보드에서 실행하는 게임과 펫, PC 컨트롤러, ESP32 하드웨어 프로젝트를 모은 저장소입니다.

Games, pets, PC controllers and hardware projects for ESP32 boards.

| Project / 프로젝트 | Documentation / 문서 |
|---|---|
| Equalization Tool · 휴대용 이퀄라이징 압력 측정기 | [조사 및 설계안](equalization-tool/README.md) · [Wi-Fi 웹·OLED QR 실물 테스트](equalization-tool/firmware/WebQrTest/README.md) · BMP180/HX710B 비교, 버튼, 충전식 배터리 |

| Board / 보드 | Documentation / 문서 |
|---|---|
| ESP32-S3FH4R2 · 0.85-inch LCD · 128×128 | [로키 홀로아바타](esp32s3_holo/README.md) · [동작 미리보기](esp32s3_holo/preview.gif) |
| ESP32-C3 mini · 0.42-inch OLED · 72×40 | [한국어](esp32c3mini-oled0.42-72x40/README.md) · [English](esp32c3mini-oled0.42-72x40/README.en.md) · [사용 가이드 / User guide](esp32c3mini-oled0.42-72x40/USER_GUIDE.md) |

```sh
git clone --recurse-submodules https://github.com/despild/esp32-micro-world.git
```

Separate modules / 독립 모듈:

- [esp32c3-doom](https://github.com/despild/esp32c3-doom): native, silent Doom / 보드 내부에서 실행하는 무음 Doom.
- [esp32c3-arduboyzelda](https://github.com/despild/esp32c3-arduboyzelda): playable Pocket Quest experimental port, original replacement artwork and saved progress / 플레이 가능한 Pocket Quest 실험판. 자체 에셋·저장 기능을 포함하며 통합 펌웨어에서도 실행됩니다.

The board folder includes source, a Windows controller and firmware binaries without Doom WAD data. See its documentation for hardware, licenses and build instructions.

보드 폴더에는 소스, Windows 컨트롤러, Doom WAD 데이터를 제외한 펌웨어가 들어 있습니다. 하드웨어·라이선스·빌드 방법은 해당 폴더 문서를 참고하세요.
