# HD-6 Saturator

**H Drive**를 중심으로 다섯 가지 새츄레이션을 직렬로 연결한 플러그인입니다. 뒷단에는 더블러와 3밴드 EQ가 있습니다.
화면은 빈티지 랙 장비 두 대의 실제 사진을 그대로 쓰고, 노브와 스위치, VU 바늘만 실제로 움직이게 만들었습니다.

- 포맷: **VST3** (Windows / macOS), **AU** (macOS), 스탠드얼론
- 채널: **모노**, **스테레오**, 모노 입력 → 스테레오 출력 (모노 트랙에서도 DOUBLER WIDE로 스테레오 확장 가능)
- 창 크기 조절: 35%~100% (모서리 드래그)

![UI](docs/ui-preview.png)

## 신호 흐름

```
입력 → [ H DRIVE → TAPE → TRANS → TUBE → DISTORTION ]  (2x / 4x 오버샘플링)
     → AUTO GAIN → DOUBLER → EQ (LOW / MID / HIGH) → OUTPUT LEVEL → LIMITING → 출력
```

## 위쪽 유닛: 드라이브

드라이브 노브의 눈금은 원래 장비 그대로 **∞(왼쪽 끝) = 꺼짐**, **0(오른쪽 끝) = 최대**입니다. 각 노브 아래 LOW/HI 스위치는 그 단의 성격을 바꿉니다.

| 노브 | 내용 | LOW / HI 스위치 |
|---|---|---|
| **H DRIVE** | 시그니처 드라이브. 바이어스를 건 비대칭 tanh 곡선으로 짝수 배음을 만듭니다. 10 Hz DC 제거, 12 kHz 고음 다듬기, 자동 음량 보정 포함 (RX-47의 DRIVE와 같은 회로) | **BIAS**: LOW = 원래의 H Drive (바이어스 0.18, 최대 24 dB) / HI = Hot (바이어스 0.32, 최대 30 dB) |
| **TAPE** | 프리엠퍼시스 → 부드러운 자기 포화 → 디엠퍼시스. 헤드 범프, 고음 손실 | **SPEED**: LOW = 7.5 ips (더 진하고 어두움) / HI = 15 ips (더 넓고 깨끗함) |
| **TRANS** | 트랜스포머. 저역부터 먼저 포화되고, 2차 배음이 살짝 더해짐 | **IRON**: LOW = 가벼운 코어 (고음이 열림) / HI = 무거운 코어 (저역이 두껍고 고음이 둥글어짐) |
| **TUBE** | 진공관. 세게 칠수록 바이어스가 움직이고 전원이 처지는 새그(sag) 포함 | **GAIN**: LOW = 3극관 (따뜻함, 짝수 배음) / HI = 5극관 (단단함, 홀수 배음, 프레즌스) |
| **DISTORTION** | 디스토션 | **GAIN**: LOW = 오버드라이브 (미드 중심) / HI = 퍼즈 (하드, 비대칭) |
| **DOUBLER** | OFF, 10~60 ms. 짧고 미세하게 흔들리는 딜레이 두 개로 더블링 | **WIDTH**: LOW = 좁게 / HI = 넓게 |
| **AUTO GAIN** 로커 | 켜면 드라이브 단에서 커진 음량을 입력 음량에 맞춰 줍니다. 소리 차이만 공정하게 비교할 때 편리합니다 | 위 = 켜짐 |

## 아래쪽 유닛: EQ와 출력

| 노브·스위치 | 내용 |
|---|---|
| **LOW** | 100 Hz 로우 셸프, ±12 dB (눈금 5 = 0 dB) |
| **MID** | 1.2 kHz 피크, ±12 dB (눈금 5 = 0 dB) |
| **HIGH** | 8 kHz 하이 셸프, ±12 dB (눈금 10 = 0 dB) |
| **OUTPUT LEVEL** | −18~+18 dB (눈금 5 = 0 dB) |
| **LIMITING** | 출력 리미터 (천장 −0.3 dBFS) |
| **OVERSAMPLING** | 드라이브 단을 2배 또는 4배로 처리. 4X는 고음이 더 깨끗하지만 CPU를 더 씁니다 |
| **METER** | VU가 입력(IN) 또는 출력(OUT)을 보여 줍니다. 0 VU = −18 dBFS |
| **POWER** | OFF = 바이패스 (지연 보정 포함). 미터 창이 어두워집니다 |

노브는 위/아래로 드래그해 돌리고, 더블클릭하면 기본값으로 돌아갑니다. 돌리는 동안 값이 표시됩니다.

## 빌드 (GitHub 자동 빌드)

1. 새 GitHub 저장소에 이 폴더의 내용물을 전부 올립니다. `.github` 숨김 폴더도 함께 올려야 합니다.
2. **Actions** 탭에서 Windows와 macOS 빌드가 자동으로 실행됩니다 (약 10~15분).
3. 완료되면 **Artifacts**에서 `HD6-Saturator-Windows`, `HD6-Saturator-macOS`를 내려받습니다.

`.github` 폴더가 올라가지 않았다면 **Add file → Create new file**에서 이름을 `.github/workflows/build.yml`로 입력하고, 같은 파일의 내용을 붙여넣으면 됩니다.

직접 빌드할 때는 다음 명령을 씁니다.
```
cmake -B build
cmake --build build --config Release
```
Windows에서는 Visual Studio가, macOS에서는 Xcode가 필요합니다.

## 설치

- **Windows**: `HD-6 Saturator.vst3` 폴더를 `C:\Program Files\Common Files\VST3\`에 복사합니다.
- **macOS**: VST3는 `~/Library/Audio/Plug-Ins/VST3/`, AU는 `~/Library/Audio/Plug-Ins/Components/`에 넣습니다. 실행이 막히면 다음을 실행하세요.
  `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"HD-6 Saturator.vst3"`

큐베이스에서는 *Studio → VST 플러그인 관리자*에서 다시 검색하면 *Distortion* 카테고리에 나타납니다.

## 파일 구성
```
Source/HD6DSP.h            H Drive, Tape, Trans, Tube, Distortion, Doubler, 필터
Source/PluginProcessor.*   파라미터, 신호 흐름, 오토 게인, EQ, 리미터, 바이패스
Source/PluginEditor.*      사진 패널, 회전하는 노브, 스위치, VU 바늘
Resources/panel.jpg        패널 사진 (노브·바늘·글자를 지우고 새 이름을 넣은 것)
Resources/knob_*.png       사진에서 오려 낸 노브 (실시간 회전)
Tests/TestMain.cpp         오프라인 테스트 (-DHD6_BUILD_TESTS=ON)
```

참고: 패널 사진의 미터에 있던 원래 제조사 로고는 지우고 "H DRIVE"로 바꿨습니다. 판매나 공개 배포를 할 계획이라면, 원래 장비와 너무 닮은 외형도 문제가 될 수 있으니 상표·디자인 권리를 확인하세요. JUCE 8은 AGPLv3 또는 상용 라이선스로 제공됩니다.
