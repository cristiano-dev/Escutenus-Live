# Proveniência e distribuição

| Componente | Condição do perfil entregue |
|---|---|
| NeMo-Speech.cpp | Apache-2.0. O pacote Linux inclui LICENSE, NOTICE, THIRD_PARTY_NOTICES e avisos das bibliotecas incorporadas. A revisão CPU é v0.3.0, commit 20999cc921d2b14aa58708f61756a8b2e787ba20. |
| ggml/llama.cpp | MIT. Submódulo bd4f514db14d87fded667787a7a963bfbaa98e89. Aplicar a série upstream na ordem de patches/series. Os hashes estão em docs/reproducao. |
| Sparrowhawk, OpenFST e dependências | Usar os avisos de cada projeto copiados da instalação do runtime. A preparação Linux fixa Sparrowhawk d9d68e7155b2b2cd64f578144c32b4e09674f43d, OpenFST 4b24085df48c79342e69a81fbe84fea27c081f18, Protobuf f0dc78d7e6e331b8c6bb2d5283e06aa26883ca7c e RE2 3a8436ac436124a57a4e22d5c8713a2d42b381d7. SentencePiece está na revisão 31646a467d2051eb904e0b45de3a73e91fe1c1e3. |
| Gramáticas PT | Grafos portugueses do pacote nemo_text_processing 1.2.0. FAR gerados por tools/build_grammars.py com Pynini 2.1.7 em Python 3.12 Linux. Apache-2.0. LICENSE e NOTICE acompanham os grafos. |
| Modelos ASR e diarização | Ambos os cartões indicam OpenMDW-1.1. Obter os pesos GGUF nas revisões e hashes de docs/reproducao/modelos.json. Os pacotes do aplicativo recebem os modelos separadamente. Preservar licença, atribuições e cartões ao redistribuir pesos. |
| Qt 6 Core, Network, Gui e Widgets | Usar bibliotecas compartilhadas conforme a licença escolhida, incluindo LGPLv3/GPL ou contrato comercial. O pacote Linux consome o Qt do sistema. Para redistribuição Windows com Qt LGPL, incluir os textos de licença, avisos e a forma de obter as fontes correspondentes e substituir as DLLs. |
| PortAudio | Licença permissiva MIT do PortAudio. No Linux a biblioteca vem da distribuição. Ao distribuir a DLL Windows, acompanhá-la do texto de licença da versão fornecida. |
| DeckLink SDK 15.0 e Desktop Video | Obter o SDK e o driver diretamente da Blackmagic sob os termos correspondentes. No Linux foi compilado o arquivo de dispatch do SDK. Preservar o aviso do dispatch. SDK e driver instaláveis ficam fora do pacote. |
| Perfil de laboratório CUDA GTX 960 | O binário CPU distribuído usa apenas CPU. O perfil CUDA utiliza instalação local externa, cuBLAS, cuBLASLt e CUDART. Aplicar a licença do CUDA Toolkit e a lista de redistribuíveis da versão antes de oferecer um pacote GPU. |
| Material de referência | Autorização de redistribuição do conteúdo audiovisual e do texto pendente. Arquivos originais e relatórios com transcrição permanecem locais. |

Fontes primárias e termos: [NeMo-Speech.cpp](https://github.com/NVIDIA/NeMo-Speech.cpp), [exportação de gramáticas NVIDIA](https://github.com/NVIDIA/NeMo-text-processing/blob/main/tools/text_processing_deployment/pynini_export.py), [ASR](https://huggingface.co/nvidia/nemotron-3.5-asr-streaming-0.6b), [diarização](https://huggingface.co/nvidia/Nemotron-3-Diarization), [OpenMDW-1.1](https://openmdw.ai/license/1-1/), [Qt](https://doc.qt.io/qt-6/licensing.html), [PortAudio](https://www.portaudio.com/license.html), [SDK Blackmagic](https://www.blackmagicdesign.com/developer/products/capture-and-playback/sdk-and-software).

## Reprodução do perfil CUDA local

O artefato já instalado nesta bancada usa a base upstream 536b17a41bef62d2a67a40ed3df61df26a4389fe e o commit local ff54eec64ff45a97eb0d1c7e837adddee79eab05. A alteração de versão necessária à compilação está em `docs/reproducao/versao-gtx960.patch`. A cópia de trabalho inclui o patch de cache de tensores mistos e o acesso à pontuação tardia em `runtime-gtx960.patch`. As palavras e rótulos consumidos pela aplicação continuam vindo dos acessores públicos da ABI C. Para reproduzir o código de inferência a partir da base, aplique os dois patches e use a série ggml da própria base. O commit local também contém alterações de workflow e documentação sem efeito na compilação de inferência Linux.

Toolchain CUDA 12.9, GCC/G++ 14.3, arquitetura 52, CMake/Ninja, Release, AVX/F16C/SSE4.2, flags de host `-march=ivybridge -mno-avx2 -mno-fma`. ASR, DIAR, CLI, GGML_PATCHED e WITH_NORM habilitados. CUDA_GRAPHS habilitado, CUDA_FA e CUBLAS_SHIM desligados, TTS, NMT, S2S, SPEECHLM, GRPC e HTTP desligados. O arquivo `runtime-gtx960.sha256` identifica as bibliotecas efetivamente usadas. Configure o aplicativo com `-DNEMO_PROFILE=gtx960-local -DNEMO_PREFIX=... -DNEMO_SOURCE=...` para esse perfil. O dispositivo 0 precisa abrir e executar a inferência de prova. O perfil v0.3.0-cpu seleciona CPU explicitamente.

As duas bases incorporam [retenção de frames até a atribuição](https://github.com/NVIDIA/NeMo-Speech.cpp/pull/70) e [correção nativa do instante de atribuição e do tempo das palavras](https://github.com/NVIDIA/NeMo-Speech.cpp/pull/87). Os commits são caa3f47c7c75fa2e9e6340272ebad57c1647dd44 e c540e21167017d2e34444f2fc2d70649065dc500.

## Regenerar os arquivos FAR

Em ambiente de preparação Python 3.12 com `nemo_text_processing==1.2.0`, `pynini==2.1.7` e dependências de importação (regex, tqdm, joblib, sacremoses, cdifflib e editdistance), execute:

```sh
python tools/build_grammars.py build/gramaticas/pt
python tests/itn.py build/live/escutenus-worker build/gramaticas/pt
sha256sum build/gramaticas/pt/*.far
```

O wheel NeMo Text Processing usado tem SHA-256 dd78657a0f031023de8b2c8fee6b55d71f444485826f7b507881e407afa5d804. O wheel Pynini cp312 Linux usado tem SHA-256 574985fb1cae220ac96caa30476d764fe6d8991cc4f378d83e276591118eb10a. O empacotamento Python padrão do NeMo declara Pynini 2.1.6.post1. O gerador foi ensaiado com a combinação explicitamente indicada. A execução normal do aplicativo usa somente os FAR compilados. Os hashes do conjunto distribuído estão em `docs/reproducao/gramaticas.sha256`.

## Restaurador de vírgulas em português

Os pesos da versão 1 estão em `assets/punctuation/pt-comma.tsv`, incorporados aos executáveis pelo Qt. O treino usa Porttinari-base 2.1 (Universal Dependencies r2.16). A atribuição e a licença CC BY 4.0 acompanham os pacotes em `packaging/licenses/Porttinari.txt`. [Fonte dos dados](https://github.com/UniversalDependencies/UD_Portuguese-Porttinari/tree/r2.16)

Para reproduzir, use NumPy 2.3.5 e SciPy 1.16.3 e execute o comando abaixo a partir da raiz. Essas bibliotecas são usadas no treino. O aplicativo executa o classificador em C++.

```sh
OPENBLAS_NUM_THREADS=1 python3 tools/train_commas.py pt_porttinari-ud-train.conllu pt_porttinari-ud-test.conllu assets/punctuation/pt-comma.tsv
```

| Artefato | SHA-256 |
|---|---|
| Treino r2.16 | `d9d3d76ac9ac8cb569c42a698cc60721e088db7c7e90401582aab68aa9ca85d3` |
| Teste r2.16 | `08e51c3687f2800ea45445cb48c7030832984c316b1c39757606499b8e7577b9` |
| Pesos TSV v1 | `23846fa60f5b985b4603b886201d48c345af8278f32dfa9b6077d1e44f33f4f5` |
