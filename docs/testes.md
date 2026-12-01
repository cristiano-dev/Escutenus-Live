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

## Cadeia física

No ambiente de transmissão, anote placa, modelo e firmware do Evertz, driver, formato SDI, canal de áudio/CC, decoder e roteamento. Confirme o nível de canal com sinal conhecido. Abra a prévia e comute entre vozes. Após iniciar envio, confira no decoder a inserção e a recepção, os acentos em “ação, já, órgão”, as trocas, as quebras, roll-up e limpeza. Interrompa e restabeleça o TCP durante uma frase. Registre também silêncio, mudança de microfone, sobreposição, exclusão de conteúdo anterior e troca de fonte. Meça latência entre referência audiovisual e exibição, p95/máximo, descartes e continuidade durante o período de produção desejado. Uma conexão TCP atesta conectividade de rede.
