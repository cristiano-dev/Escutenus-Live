# Execução e interpretação dos ensaios

## Sem modelos

```sh
ctest --test-dir build/live --output-on-failure
QT_QPA_PLATFORM=offscreen build/live/escutenus-live --smoke-test
python3 tools/simulator.py --port 19084
```

CTest exercita os vetores 608 (caracteres básicos, especiais, estendidos, serviços CC e quebra de linha), enquadramento IPC, erro e truncamento, fila de publicação, prazo e atualização tardia por índice de palavra, provisórios revisáveis, esvaziamento de EOF e rotulagem anônima. O executável de integração usa a mesma sessão, leitor WAV e saída TCP da GUI. O motor determinístico existe apenas nos alvos de teste. Os testes de gramática precisam do mecanismo e dos FAR, dispensando pesos de fala.

O teste de áudio lê o segundo canal de arquivos sintéticos, amostras PCM e float e blocos de 10, 160 e 1000 ms a 8, 16, 44,1, 48 e 96 kHz. Na produção a ABI NeMo recebe a taxa real e reamostra em um stream contínuo. O teste upstream `test_audio_resampler` verifica o conversor nativo. A entrada ao vivo usa fila limitada (2 s no PortAudio, 32 pacotes na DeckLink). Overflow, salto no relógio, mudança de formato ou falta de blocos interrompem a sessão e descartam o estado afetado.

O simulador interpreta Direct Control modo 4 com C1–C4, EDM, RU2/3/4, CR, preâmbulo na linha 15 e as tabelas de caracteres do perfil. Faz negociação binária Telnet, interpreta IAC fragmentado, aceita XON/XOFF de teste, decodifica texto e registra bytes crus. Exemplos:

```sh
python3 tools/simulator.py --port 19084 --fragment 1 --delay-ms 2 --drop-after 45 --connections 2
python3 tools/simulator.py --port 19084 --pause-ms 50
```

`--fragment` limita cada leitura TCP. `--drop-after` corta a primeira conexão. Uma instância aceita nova conexão em seguida. A aplicação reinicia os controles e a linha 608 a cada ativação e descarta dados pendentes de conexão anterior. A taxa de saída reserva pelo menos 34 ms por par, 67 ms para pares de controle repetidos pelo modo 4. O simulador mostra somente a tela do serviço selecionado. Não gera SDI, VANC ou dados RF. Os bytes esperados dos testes foram escritos separadamente do codificador. [Manual HD9084, cap. 4](https://manualzz.com/doc/19895475/evertz-hd9084-hdtv-caption-encoder-instruction-manual)

## Modelos locais e referência

Coloque os originais em `tests/fixtures/audio/referencia_01/` ou informe seus caminhos absolutos. Verifique SHA-256 e formato contra `metadados.json` e mantenha cópias derivadas fora do diretório dos originais. A referência da execução inicial contém um WAV de 650,003 s e uma transcrição textual. Os arquivos volumosos e o conteúdo editorial não acompanham o Git.

```sh
build/live/escutenus-run --devices
build/live/escutenus-run sessao.json --verify
build/live/escutenus-run sessao.json --probe-audio
build/live/escutenus-run sessao.json > eventos.jsonl
build/live/escutenus-run sessao.json --send
python3 tools/benchmark.py --runner build/live/escutenus-run --config sessao.json --reference tests/fixtures/audio/referencia_01/transcricao.txt --output reports/referencia-01 --compare-itn
python3 tools/benchmark.py --runner build/live/escutenus-run --config sessao.json --reference tests/fixtures/audio/referencia_01/transcricao.txt --output reports/loopback-01 --simulator
python3 tools/retention_check.py --runner build/live/escutenus-run --config sessao.json --output reports/retencao.json
```

A última opção do benchmark escolhe uma porta efêmera em loopback, habilita envio e verifica que o simulador decodificou texto. A reprodução segue o relógio do WAV. O relatório guarda eventos, configuração, versão, hashes, tempo de parede, RTF, diferenças e transcrições. A medição de RTF com simulador inclui espera de reprodução e transmissão. O ensaio de retenção repete o áudio com 2 s de silêncio entre cópias até passar de 20 minutos em um único stream e verifica a continuidade e presença de rótulos antes e depois desse limite.

O WER lexical usa palavras alfanuméricas, caixa uniforme, remoção de diacríticos e pontuação e distância de Levenshtein. O relatório separa substituições, deleções e inserções. A divisão é pelo número de palavras da referência. Mantém números na forma presente em cada texto. A métrica lexical principal usa o resultado ASR original. Há também WER com acentos, distância da sequência de sinais de pontuação e WER do texto após ITN. Esta última depende da representação editorial dos numerais. Para avaliar a correção da ITN contra uma edição humana escrita, forneça `--written texto-normalizado.txt`. Para impor limites, acrescente `--max-wer 0.08 --max-rtf 1.0`, por exemplo. Os limites são decisões da operação. Um limite excedido produz status de saída 1.

A opção `--speakers locutores.json` usa uma lista `{"words":[{"start":1000,"text":"bom","speaker":"A"}]}` em milissegundos de mídia. Compara trocas por proximidade temporal sem reutilizar a mesma troca e conta coincidências da palavra de origem. `--tolerance` define a tolerância em ms. Nenhum identificador precisa coincidir entre referência e modelo. A ausência da anotação humana gera pendência explícita.

Para comparação com o upstream, selecione o mesmo perfil, pesos, idioma, endpoint, bloco e backend e use `nemo-speech transcribe trecho.wav --stream --endpointing --device cpu --model ASR --diarize --diar-model DIAR --word-times --language pt --format json --no-batching`. No comparativo de 16 s foi usado `segmentMs=30000`, sem corte forçado no trecho. Compare em ordem cada tupla (texto, início, fim, locutor), convertendo os segundos do CLI em milissegundos.

## Consultar o WER e conferir o contexto

O benchmark imprime uma linha por variante com a taxa de erro lexical, as palavras da referência (N), as substituições (S), as deleções (D) e as inserções (I). Um limite configurado é avaliado com a precisão integral da taxa. O caminho final aponta para o relatório completo.

```sh
ctest --test-dir build/rapido -R '^wer$' --output-on-failure
python3 tools/wer.py reports/referencia-gpu-literal
python3 tools/wer.py reports/referencia-gpu-literal --max-wer 0.08
```

A consulta lê `resumo-wer.json` e, em execuções antigas, `relatorio.json`. Pode ser repetida sem carregar os modelos. O limite de consulta vale apenas para o comando atual. O código de saída é 0 para sucesso, 1 quando um limite é excedido ou o benchmark original reprovou, e 2 para relatório inválido ou erro de uso.

| Arquivo local | O que consultar |
|---|---|
| `resumo-wer.json` | Contagens, taxa e critérios de aceitação. |
| `relatorio.json` | Texto produzido, diferenças com a referência, texto após ITN, versões e configurações. |
| `<variante>/eventos.jsonl` | Hipóteses e finais na ordem de emissão, com tempos e locutores quando disponíveis. |
| `<variante>/runner.stderr.log` | Diagnóstico do processo em novas execuções. Pode conter transcrição. |

Para revisar a transcrição e o diff de uma variante em um editor, é possível extraí-los para um arquivo local. Por exemplo, com o utilitário opcional `jq`:

```sh
jq -r '.execucoes.configurado | .transcricao, "", (.diferencas[])' reports/referencia-gpu-literal/relatorio.json > reports/referencia-gpu-literal/revisao.txt
```

## Ensaios adicionais com modelos locais

O ensaio acústico cria um WAV temporário de nove segundos a partir da referência PCM16 mono de 16 kHz. Ele intercala silêncio, ruído com semente fixa, dois trechos sobrepostos e fala isolada. Verifica o relógio dos blocos, os níveis nos extremos, os tempos emitidos e o domínio dos rótulos de locutor.

```sh
python3 tests/acoustic.py --runner build/live/escutenus-run --config sessao.json --output reports/acustico.json
python3 tools/audit_run.py reports/loopback-01/configurado
```

Para verificar a correção upstream #70 diretamente no modelo de diarização, use o checkout CPU indicado nas instruções de compilação. O ensaio reduz o gatilho de compactação para 400 frames e a retenção para 200. Ele mantém uma reserva para a atribuição de palavras no início do stream, alimenta 12 segundos de áudio, libera a reserva e alimenta outros seis segundos. O teste exige que os frames iniciais sobrevivam enquanto a reserva existir e que o buffer avance após a liberação.

```sh
cmake -S "$NEMO_SRC" -B "$NEMO_BUILD" -DCMAKE_PROJECT_TOP_LEVEL_INCLUDES="$PWD/tests/upstream-checks.cmake"
cmake --build "$NEMO_BUILD" --target escutenus-test-retention
"$NEMO_BUILD/escutenus-test-retention" "$DIAR_GGUF"
```

Para verificar a prévia do pacote extraído, informe um arquivo de sessão com modelos locais e um WAV curto com fala. O comando abaixo usa o backend de janelas fora de tela do Qt, aciona **Iniciar prévia** e encerra ao concluir o WAV. O resultado registra se os dois campos da janela receberam texto. O projeto habilita esse comando nos builds com testes.

```sh
QT_QPA_PLATFORM=offscreen OMP_THREAD_LIMIT=2 OMP_WAIT_POLICY=PASSIVE "$PACOTE/bin/escutenus-live" --test-preview --config sessao-curta.json
```

## Cadeia física

No ambiente de transmissão, anote placa, modelo e firmware do Evertz, driver, formato SDI, canal de áudio/CC, decoder e roteamento. Confirme o nível de canal com sinal conhecido. Abra a prévia e comute entre vozes. Após iniciar envio, confira no decoder a inserção e a recepção, os acentos em “ação, já, órgão”, as trocas, as quebras, roll-up e limpeza. Interrompa e restabeleça o TCP durante uma frase. Registre também silêncio, mudança de microfone, sobreposição, exclusão de conteúdo anterior e troca de fonte. Meça latência entre referência audiovisual e exibição, p95/máximo, descartes e continuidade durante o período de produção desejado. Uma conexão TCP atesta conectividade de rede.
