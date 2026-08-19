# ThirdParty

외부 라이브러리. **저장소에 커밋하지 않는다** (`.gitignore`) — DirectXTK 정적 라이브러리가
Debug 36MB / Release 16MB라 합쳐 52MB다.

새 머신에서 빌드하려면 아래대로 채워야 한다.

---

## DirectXTK — DDS 텍스처 로딩

Triworld `Src/Texture.cpp`가 `CreateWICTextureFromFileEx` → 실패 시
`CreateDDSTextureFromFileEx` 순서로 읽었다. Triworld 에셋의 텍스처 중 DDS가
가장 많고(160개) 전부 BC 압축(DXT1 등)이라, 같은 그림을 내려면 같은 경로가 필요하다.

**쓰는 것은 `DDSTextureLoader`뿐이다.** WIC 쪽은 `Core/ImageIO`(직접 작성)를 쓴다.

### 필요한 파일 배치

```
ThirdParty/DirectXTK/
  include/DDSTextureLoader.h
  lib/x64/Debug/DirectXTK.lib
  lib/x64/Release/DirectXTK.lib
```

### 받는 방법

**(1) NuGet** — 패키지 `directxtk_desktop_win10` (검증한 버전: `2025.10.28.2`)

```
nuget install directxtk_desktop_win10 -Version 2025.10.28.2 -OutputDirectory packages
```

받은 패키지에서 위 세 파일만 옮긴다.

```
packages/directxtk_desktop_win10.<ver>/include/DDSTextureLoader.h
packages/directxtk_desktop_win10.<ver>/native/lib/x64/Debug/DirectXTK.lib
packages/directxtk_desktop_win10.<ver>/native/lib/x64/Release/DirectXTK.lib
```

**(2) 소스 빌드** — https://github.com/microsoft/DirectXTK

**(3) 같은 머신에 4QEngine이 있으면** 그쪽 `packages/`에서 복사한다.

```powershell
$src = "C:\ys\4QEngine\packages\directxtk_desktop_win10.2025.10.28.2"
$dst = "ThirdParty\DirectXTK"
Copy-Item "$src\include\DDSTextureLoader.h"            "$dst\include\"
Copy-Item "$src\native\lib\x64\Debug\DirectXTK.lib"    "$dst\lib\x64\Debug\"
Copy-Item "$src\native\lib\x64\Release\DirectXTK.lib"  "$dst\lib\x64\Release\"
```

### 왜 패키지 전체를 안 두는가

패키지 전체가 633MB다 (ARM64 / x86 / Spectre 변형 포함). 쓰는 것은 x64 두 개와
헤더 하나뿐이라 그것만 둔다.
