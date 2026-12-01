# Validação observada em 30 de novembro de 2026

Ambiente Linux x86-64 Ubuntu 26.04, Intel Xeon E3-1240 V2, GCC 15.2, Qt/Qt Test 6.10.2, CMake 4.4.3 e Ninja. Modelos GGUF Q8_0 e gramáticas identificados pelos manifestos de reprodução. O perfil CPU usa NeMo-Speech.cpp v0.3.0. O perfil CUDA de laboratório foi executado fora da sandbox com a GTX 960 e seu runtime 0.4.0 identificado por hash. Os ensaios de inferência abaixo ocorreram na árvore de desenvolvimento sobre aa350317 com a identificação 0.1.0-dev+local.

| Ensaio | Resultado observado |
|---|---|
| WAV de referência → ASR + diarização, sem ITN | 650,0026875 s de áudio. Leitura sem espera de reprodução em 249,198 s, RTF 0,3834 na GTX 960. |
| Qualidade lexical | 1.668 palavras de referência, 54 substituições, 14 deleções, 25 inserções. WER 5,5755%. Com diacríticos, 5,6355%. |
| Pontuação | Distância de 153 edições em 156 sinais de referência. A sequência de sinais do ASR divergiu substancialmente da edição humana. |
| WAV → ASR → ITN → 608 → simulador | Reprodução integral com relógio de mídia e drenagem em 659,982 s. 15 expressões normalizadas, 1.096,459 ms acumulados de ITN, p95 de 23,304 ms por final com texto. WER lexical original idêntico à execução sem ITN. O WER da forma escrita contra a mesma referência falada foi 7,9137%. |
| Auditoria independente em loopback | 9.825 caracteres reconstruídos, iguais aos 9.825 previstos nas legendas confirmadas, incluindo espaços e marcadores. 329 quebras de linha, duas limpezas, uma conexão e uma saída de Direct Control. Sem aviso de descarte na execução de referência. |
| Comparação direta com o CLI upstream | Em derivado de 16 s, CPU v0.3.0, idioma pt, 50/50 tuplas de texto, início, fim e locutor idênticas. Sem corte forçado dentro do trecho. |
| PortAudio / PipeWire | Dispositivos enumerados sem captura. Três segundos de leitura pelo dispositivo PipeWire no host, canal 1, 44,1 kHz, 30 blocos, 132.300 amostras, pico zero. Não houve fala audível nesse ensaio. |
| DeckLink | Adaptador compilado com headers e dispatch do SDK oficial 15.0. A enumeração do host não retornou placa de captura SDI. |
| Preparação offline e gramáticas | Importação local dos dois modelos e FAR, com SHA-256. Os testes do auxiliar exercitaram sete classes, expressões fora da gramática e incompletas, acentos, pontuação, limites de locutor e intervalos de origem. |
| Componentes upstream | Testes de reamostragem, estado de diarização, política de fim de enunciado e transcrição provisória do checkout v0.3.0 passaram na CPU. |

Os oito identificadores apareceram na sessão de referência. A ausência de locutores.json impede quantificar a acurácia das trocas e a correspondência com a palavra humana. Falta uma referência humana da forma escrita para avaliar a qualidade editorial de ITN. Os tempos do relatório são desta execução e deste hardware.

A validação SDI de ponta a ponta exige DeckLink, HD9084 e decoder no destino. Permanecem para o ambiente de transmissão: recepção física dos caracteres e controles, sincronismo audiovisual e continuidade durante o turno real de operação. O projeto contém build e instalador Windows. A execução nativa do aplicativo e do instalador Windows ainda precisa de uma bancada Windows.
