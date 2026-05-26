# Zombie Deadline FPS

Jogo C++ para Windows, sem engine externa, feito com Win32 + GDI. O objetivo e matar 10 zumbis em ate 7 minutos.

## Controles

- `W`, `A`, `S`, `D`: mover
- Mouse: girar camera
- `Q` / `E` ou setas esquerda/direita: girar camera alternativa
- Mouse esquerdo ou `Espaco`: atirar
- `R`: reiniciar
- `Esc`: sair

## Como instalar como aplicativo

Depois de compilar, execute:

```powershell
.\build\ZombieDeadlineFPSSetup.exe
```

O instalador cria:

- Aplicativo em `%LOCALAPPDATA%\Programs\ZombieDeadlineFPS`
- Atalho no Menu Iniciar
- Atalho na Area de Trabalho
- Entrada em **Apps instalados** para desinstalar

## Como compilar no VS Code

1. Instale o VS Code.
2. Instale a extensao **C/C++** da Microsoft.
3. Instale um compilador C++:
   - Recomendado: **Visual Studio Build Tools 2022**, com o workload **Desktop development with C++**.
   - Alternativa: **MSYS2 MinGW 64-bit**, adicionando o `g++.exe` ao `PATH`.
4. Abra esta pasta no VS Code:
   `C:\Users\Wallacy\Documents\Codex\2026-05-23\crie-um-jogo-em-cc-de`
5. Pressione `Ctrl + Shift + B` e escolha **Build game**.
6. Rode o jogo direto pelo terminal:
   `.\build\ZombieDeadlineFPS.exe`
7. Ou instale como app:
   `.\build\ZombieDeadlineFPSSetup.exe`
8. Para depurar, abra a aba **Run and Debug** e escolha **Run ZombieDeadlineFPS**.

Tambem existe a task **Run game**, que compila e executa em seguida.

## Estrutura

```text
.
|-- CMakeLists.txt
|-- README.md
|-- scripts/
|   `-- build.ps1
|-- src/
|   `-- main.cpp
`-- .vscode/
    |-- launch.json
    `-- tasks.json
```

## Por que o codigo foi organizado assim

- `World` concentra mapa, colisao e raycasting.
- `Game` concentra regras: tempo limite, zumbis, tiro, vitoria e derrota.
- `Application` concentra a janela Win32 e o loop principal.
- `installer.cpp` gera um instalador por usuario, com atalhos e registro de desinstalacao.
- O renderer usa um buffer pequeno e amplia a imagem para criar visual retro de FPS, com custo baixo.
- O projeto evita dependencias externas para facilitar a compilacao em qualquer Windows com compilador C++ instalado.
