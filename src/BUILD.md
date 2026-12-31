# Compilação

Este projeto usa C++20, Dear ImGui v1.91.9b, Win32, Direct3D 11 e WinHTTP.
Compile com Zig 0.14.1 para Windows x64 usando build.bat da raiz.
O executável e os recursos incorporados funcionam sem instalar o compilador.

O código da interface fica em interface.cpp, pages.hpp, controls.hpp,
effects.hpp, preview.hpp e popups.hpp. O desenho compartilhado de ESP está
em esp.hpp. runtime.hpp converte os dados lidos por engine.hpp e movimenta
o mouse somente com o bind pressionado e o Roblox em primeiro plano.

discord.hpp implementa o handshake IPC e a leitura do avatar no CDN oficial.
overlay.hpp cuida da janela e do foco. desktop.cpp reúne os modos de execução.

Os argumentos --test, --snapshots, --snapshots-discord, --discord e --smoke
executam os testes documentados no README. O diretório de trabalho recebe
os relatórios e capturas. Os dois primeiros não conectam ao jogo.

As dependências de terceiros são o Dear ImGui, sob licença MIT em
vendor/imgui/LICENSE.txt, e Poppins, sob OFL em assets/OFL.txt.

## Driver e shellcode

- `drivers/build_rrk.bat` compila `drivers/rrk.c` com `zig cc` (headers DDK do
  Zig + import lib gerada de `drivers/ntoskrnl.def`) e linka com o `link.exe`
  do MSVC 14.52 (`/DRIVER /ENTRY:DriverEntry`). Saída: `drivers/build/rrk.sys`,
  copiada para `src/assets/rrk.sys` e embutida como RCDATA 120 em `assets.rc`.
- `drivers/sc.asm` é montado com `ml64`; `drivers/coff_meta.py` resolve a
  relocação PC-relative de `sc_cfg` (o objeto não é linkado) e
  `drivers/gen_sc_header.py` gera `src/rr/sc_blob.hpp` a partir de
  `drivers/build/sc.bin` + `sc_meta.hpp`. O stub usa
  `ExAllocatePool2(POOL_FLAG_NON_PAGED_EXECUTE = 0x80, ...)`.
- RVAs do ntoskrnl 19045 usadas pelo mapper ficam em `src/rr/drvmap.cpp`:
  hook `NtQueryQuotaInformationFile 0x898570`, slack `0x9b6e20`,
  `ExAllocatePool2 0x9b7280`, `IoCreateDriver 0x79a9e0`,
  `PsGetCurrentProcess 0x2bfb80`, `MmCopyVirtualMemory 0x679ab0`.
- O symlink do device é criado em `\GLOBAL??\RrBus` (não `\DosDevices`), para
  funcionar em qualquer sessão de logon mesmo sendo criado dentro do worker
  elevado.
- `RREye.exe --rr-selftest` confere RVAs, relocação do stub, slack do kernel,
  bytes do hook, página física do scan, imports e tamanho do payload do `rrk`.
