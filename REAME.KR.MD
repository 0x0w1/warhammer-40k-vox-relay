# 워해머 40K: 복스 릴레이

[English](README.md)

[![릴리즈](https://img.shields.io/github/v/release/0x0w1/warhammer-40k-vox-relay?label=release)](https://github.com/0x0w1/warhammer-40k-vox-relay/releases/latest)
![갤럭시 핏3: 지원](https://img.shields.io/badge/갤럭시_핏3-지원-brightgreen)
![갤럭시 핏2: 지원 안 함](https://img.shields.io/badge/갤럭시_핏2-지원_안_함-lightgrey)
![갤럭시 핏: 지원 안 함](https://img.shields.io/badge/갤럭시_핏-지원_안_함-lightgrey)
![갤럭시 워치: 지원 안 함](https://img.shields.io/badge/갤럭시_워치-지원_안_함-lightgrey)
[![라이선스: GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-blue)](LICENSE)

갤럭시 핏3의 시계 화면과 앱 목록을 복스 터미널로 바꾸는 비공식 워해머 40,000 팬 펌웨어입니다.

![회전하는 헬멧 시계 화면 6종](fit3/fw/media/watch-faces.gif)

- 헬멧 테마 6종과 시각, 걸음 수, 심박수, 스트레스, 배터리 표시
- 휴대폰 알림을 전체 화면 터미널에 한 글자씩 출력(한글, 영어)
- 순정 앱도 같은 색으로 표시하고, 앱 제목을 누르면 순정 화면으로 전환
- 날씨 하단 예보는 좌우로 밀어 보고, 알람 시·분은 각각 위아래로 밀거나 숫자를 눌러 조절합니다.

## 설치

순정 펌웨어 `R390XXU0AZA3`가 설치된 `SM-R390`만 지원합니다. 같은 버전의 순정 펌웨어 파일과 [fit3-toolkit](https://github.com/yksen/fit3-toolkit)이 필요합니다.

```sh
make fit3-fw STOCK=/path/to/stock-aza3.bin
```

[설치 가이드](fit3/fw/README.md#빌드와-설치)를 따라 설치하세요. **설치에 실패하면 시계를 못 쓰게 될 수 있고, 처음 설치할 때는 시계를 초기화해야 합니다.** 복구할 수 있도록 순정 펌웨어 파일을 꼭 보관하세요.

## 라이선스

[GPL-3.0-or-later](LICENSE)이며, 글꼴 라이선스는 [`third_party/`](third_party/)에 있습니다. 워해머 40,000은 Games Workshop의 상표이고, 이 프로젝트는 Games Workshop과 관련이 없습니다.
