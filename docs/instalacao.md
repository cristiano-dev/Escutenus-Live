# Instalação e operação

## Linux x86-64

O pacote CPU foi construído em Ubuntu 26.04 para processador com SSE4.2, AVX e F16C. Instale as bibliotecas Qt 6 Widgets/Network, os plugins de plataforma Qt, libstdc++, libgomp e PortAudio da distribuição. Para SDI, instale o Blackmagic Desktop Video compatível. Em outra distribuição, confira as dependências e a versão da glibc com ldd ou recompile a partir do código.

Extraia o arquivo tar.gz em uma pasta do aplicativo. Dentro de escutenus-live, execute:

```sh
sha256sum -c SHA256SUMS
bin/escutenus-live
```

Na aba **Configuração e instalação**, escolha os GGUF de ASR e diarização indicados no manifesto. Aponte as gramáticas para `share/escutenus-live/itn/pt` e marque **Aplicar ITN**. Para trazer um pacote offline, use um diretório com `asr.gguf`, opcionalmente `diar.gguf` e `pt/{tokenize_and_classify,verbalize}.far`. A importação usa uma pasta temporária, verifica os hashes e publica uma cópia nova sob os dados do usuário. A opção ASR sem diarização funciona deixando o segundo caminho vazio.

Na aba **Operação**, escolha WAV, entrada do sistema ou DeckLink e o canal numerado a partir de 1. No perfil DeckLink, configure SDI 1080i59.94 e áudio incorporado no Desktop Video. A aplicação abre o fluxo após validar hashes, carregamento dos modelos e uma inferência de teste em um stream separado. **Iniciar prévia** mantém o TCP desligado. **Iniciar envio** abre o destino configurado. Aguardar a indicação **ENVIO REAL · TCP**. **Limpar** apaga a prévia e a fila de saída. Falha de rede descarta o restante da fila. Uma nova ativação começa com uma tela limpa e publica apenas os novos finais. **Parar** encerra a sessão.

Para carregar os caminhos de um arquivo de configuração logo ao abrir a janela, use `bin/escutenus-live --config sessao.json`. Para atualizar, extraia em outra pasta de instalação. Configuração, logs e pacotes de modelos usam os diretórios Qt do usuário e sobrevivem à substituição do aplicativo. O diagnóstico mostra a localização dos logs e a versão compilada.

## Compilar em Linux

Ferramentas da preparação: Git, CMake, Ninja, compilador C++20, Python 3.11+, `qt6-base-dev`, `portaudio19-dev`. O caminho para o SDK é opcional. CTest usa Qt Test, Python e sockets loopback. A compilação mínima de desenvolvimento abaixo exercita GUI, áudio, protocolo, codificação e transporte sem baixar pesos.

```sh
cmake -S . -B build/rapido -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/rapido
ctest --test-dir build/rapido --output-on-failure
```

Para habilitar a inferência, use uma instalação do runtime fixado. Preparação a partir de um checkout do NeMo-Speech.cpp, com suas dependências de compilação instaladas e as variáveis de caminho absolutas `LIVE_REPO`, `NEMO_SRC`, `NEMO_BUILD` e `NEMO_PREFIX` definidas pelo operador:

```sh
git -C "$NEMO_SRC" checkout 20999cc921d2b14aa58708f61756a8b2e787ba20
git -C "$NEMO_SRC" submodule update --init llama.cpp
(cd "$NEMO_SRC" && bash scripts/build_sentencepiece_static.sh && STATIC=1 bash scripts/build_itn_deps.sh)
cmake -S "$NEMO_SRC" -B "$NEMO_BUILD" -G Ninja -C "$LIVE_REPO/cmake/runtime-cpu.cmake" -DCMAKE_INSTALL_PREFIX="$NEMO_PREFIX"
cmake --build "$NEMO_BUILD" --target nemo-speech nemo_speech_asr_c transcribe_file diarize_file
cmake --install "$NEMO_BUILD"
cmake -S "$LIVE_REPO" -B build/live -G Ninja -DCMAKE_BUILD_TYPE=Release -DNEMO_PREFIX="$NEMO_PREFIX" -DNEMO_SOURCE="$NEMO_SRC" -DDECKLINK_SDK="$DECKLINK_INCLUDE"
cmake --build build/live
ctest --test-dir build/live --output-on-failure
python3 packaging/linux.py --build build/live --nemo "$NEMO_PREFIX" --out dist
```

O empacotador verifica o perfil binário de referência, resolve dependências do auxiliar instalado e executa os testes de ITN no conteúdo que será arquivado. Para homologar uma recompilação com outro toolchain, registre novos hashes e resultados da suíte. Na máquina de desenvolvimento, a compilação usou o prefixo de dependências já preparado via `-DNEMO_SPEECH_DEPENDENCY_PREFIX`. O CMake do aplicativo procura PortAudio e o SDK durante a configuração. A ausência desses componentes aparece no diagnóstico.

## Windows x64

Use Developer PowerShell para Visual Studio com MSVC C++20, Windows SDK com MIDL, Qt 6 para MSVC, Ninja, Python e Inno Setup. Compile a ABI C do NeMo no commit CPU acima seguindo o guia Windows upstream, com SentencePiece, ASR e diarização habilitados e `NEMO_SPEECH_WITH_NORM=OFF`. A revisão não oferece Sparrowhawk no Windows. Selecione a distribuição dinâmica de PortAudio, informando o .lib e o diretório do header quando estiverem fora do prefixo CMake.

```powershell
cmake -S . -B build/win -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$env:QT_ROOT" -DNEMO_PREFIX="$env:NEMO_PREFIX" -DPORTAUDIO_INCLUDE="$env:PA_INCLUDE" -DPORTAUDIO_LIBRARY="$env:PA_LIB" -DDECKLINK_SDK="$env:DECKLINK_INCLUDE"
cmake --build build/win
ctest --test-dir build/win --output-on-failure
./packaging/windows.ps1 -Build build/win -Runtime "$env:NEMO_PREFIX" -Stage "$PWD/dist/win" -PortAudioDll "$env:PA_DLL" -QtLicenseDir "$env:QT_LICENSES"
```

Disponibilize windeployqt e ISCC no PATH. A aba Diagnóstico informa a indisponibilidade da ITN. O instalador por usuário inclui apenas o conteúdo do diretório de preparação. Valide o instalador, seus avisos de licença e a execução offline em uma máquina Windows limpa antes da distribuição.
