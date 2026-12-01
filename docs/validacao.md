# Validação observada em 30 de novembro de 2026

Ambiente Linux x86-64 Ubuntu 26.04, Intel Xeon E3-1240 V2, GCC 15.2, Qt/Qt Test 6.10.2, CMake 4.4.3 e Ninja. Modelos GGUF Q8_0 e gramáticas identificados pelos manifestos de reprodução. O perfil CPU usa NeMo-Speech.cpp v0.3.0. O perfil CUDA de laboratório foi executado fora da sandbox com a GTX 960 e seu runtime 0.4.0 identificado por hash. Os ensaios de referência integral e comparação com o CLI ocorreram na árvore de desenvolvimento sobre aa350317 com a identificação 0.1.0-dev+local.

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

## Pacote Linux e testes de regressão

O pacote de desenvolvimento CPU foi compilado a partir do commit `ddbe22b85e7a2f9d3dc1a0d4e0b2b6235efd0580` e extraído em outra pasta no mesmo host. Todos os arquivos listados em `SHA256SUMS` passaram na verificação. Com o áudio de seis segundos e os pesos importados de um pacote offline, a janela Qt executada fora de tela exibiu texto provisório e final e terminou sem erro. O pacote depende de Qt e PortAudio instalados no sistema. O manifesto da execução registra o SHA-256 do arquivo distribuído, os hashes de áudio e pesos e a linha de base do benchmark. [Linha de base Linux](reproducao/baseline-linux.json)

| Verificação | Resultado observado |
|---|---|
| CTest, perfil Linux completo | Três suítes aprovadas. Gramática com sete classes e 12 expressões, componentes Qt e nove testes de integração. |
| CTest, perfil sem modelos e sem SDK | Duas suítes aprovadas. Perda de bloco, amostra repetida e alteração da taxa interromperam o fluxo antes de alimentar o motor com o bloco afetado. A sessão seguinte iniciou com uma nova base temporal. |
| Mistura acústica na CPU | Nove segundos, 113 blocos, 16 palavras e três finais. O teste verificou continuidade na passagem entre silêncio, ruído, mistura e fala isolada. |
| Retenção de frames no NeMo v0.3.0 | Com a reserva de frames ativa, o stream conservou os 1.144 frames emitidos desde o início. Após liberação e continuação do áudio, o primeiro índice retido avançou para 1.408. |
| Sessão contínua na GTX 960 | Um único fluxo de 1.304,005 s (21 min 44 s), no perfil CUDA 0.4.0, terminou com o relógio de origem crescente. Houve 3.073 palavras com rótulo antes do minuto 20 e 277 a partir desse ponto. |

## Restauração de vírgulas (1º de dezembro de 2026)

No Linux x86-64 com NeMo-Speech.cpp 0.3.0 em CPU, o WAV derivado de seis segundos passou de zero a três vírgulas na saudação, tanto na prévia quanto na legenda confirmada. Duas estão nas posições da referência humana e a terceira separa “Oi” do vocativo. O campo `caption` recebe a forma exibida e o campo `text` conserva a hipótese do motor.

No teste jornalístico independente do Porttinari r2.16, o classificador isolado acertou 273 posições, inseriu 43 vírgulas extras e omitiu 1.474 (precisão de 86,4% e cobertura de 15,6%). A aplicação também usa regras de vocativo e protege números e trocas de locutor. No reprocessamento dos finais arquivados em `reports/referencia-gpu-literal/configurado`, a legenda passou de uma para 20 vírgulas. Das 84 da referência humana, nove coincidiram após o alinhamento das palavras, ante zero na legenda original. A restauração é conservadora e a edição humana ainda difere em falas corridas.

As quatro suítes CTest passaram no perfil Linux CPU. A janela Qt fora de tela exibiu a prévia e o final do WAV. O decodificador do simulador Evertz recebeu a vírgula de “Oi, pessoal” em loopback.

## Pontuação nativa por idioma

O ensaio anterior de restauração descreve o commit `1cb6582`. As variantes com pontuação nativa retiram esse classificador e as expressões de saudação. Com o mesmo WAV e os mesmos pesos Q8_0, o CLI NeMo-Speech.cpp 0.3.0 em CPU recebeu três trechos de 24 segundos iniciados em 0, 319 e 623 s. Um segundo de silêncio separou os trechos. O modo streaming usou endpointing, tempos de palavra e contexto direito de um frame. As contagens abaixo são de vírgulas nas palavras emitidas pelo modelo.

| Idioma solicitado | Início | Meio | Fim |
|---|---:|---:|---:|
| pt-BR | 0 | 0 | 0 |
| pt-PT | 3 | 3 | 3 |
| auto | 3 | 1 | 3 |

No pt-BR, ampliar o contexto direito para 6 ou 13 frames também produziu zero vírgulas nas três amostras. Cada idioma condiciona toda a transcrição e pode mudar as palavras reconhecidas. A seleção fica em **Configuração e instalação → Idioma**. O diagnóstico registra o código enviado ao modelo.
