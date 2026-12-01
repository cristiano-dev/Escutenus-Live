# Arquitetura do Escutenus Live

A janela Qt controla uma sessão de cada vez. A fonte entrega amostras mono, taxa, índice da primeira amostra e sequência. O relógio da fonte é a referência da mídia. O relógio monotônico mede latência e prazos. WAV usa leitura incremental e contrapressão. Fontes físicas têm capacidade finita e sinalizam interrupções. Uma descontinuidade encerra a sessão e exige uma nova prévia.

O auxiliar recebe pedidos sequenciais pelo stdin e responde pelo stdout. Cada quadro contém comprimento unsigned de 32 bits em big-endian e JSON UTF-8 com versão 1. O PCM usa float32 little-endian em base64. Há no máximo um pedido em voo. O pai valida comprimento, versão, resposta, prazo e término do processo. stderr fica separado do protocolo. A inferência e a leitura das fontes ficam fora da thread de interface.

Um reconhecedor integrado processa ASR e diarização no mesmo stream. O runtime reamostra o canal selecionado. Os tempos em milissegundos representam emissões do encoder. Rótulo zero representa ausência de atribuição. Os oito canais de atividade da diarização V3 admitem sobreposição. O mascaramento por VAD fica desabilitado. O aplicativo conserva o rótulo retornado por palavra e o relógio da fonte, sem deslocamento ou nova associação.

A ABI distingue resultados parciais e finais por enunciado. A prévia substitui o parcial. Um final confirma as palavras para publicação uma única vez. A preparação de texto preserva cada palavra original e seus tempos e agrupa apenas dentro de um final e de um único locutor. Uma mudança de voz interrompe a expressão. ITN usa o mecanismo Sparrowhawk do runtime Linux. A publicação conserva a expressão falada se os testes de uma classe falharem. Saída transmitida é imutável.

A saída começa desligada. Uma conexão inicia uma tela limpa em Direct Control modo 4. A aplicação monta pares CEA-608 de sete bits. O HD9084 assume alinhamento no campo, repetição e paridade de transmissão. Após erro, descarte os dados pendentes e exija nova ativação. O simulador independente interpreta o perfil em loopback. A confirmação de inserção depende de decoder no destino.

Preferências, pacotes de modelos e diagnóstico ficam em diretórios do usuário. Não há gravação de áudio ou vídeo. Somente o benchmark e o simulador registram texto por solicitação. O aplicativo não busca modelos na rede durante uma sessão.

## Limites e transições

| Componente | Unidade e limite | Reação |
|---|---|---|
| IPC v1 | Prefixo de 4 bytes; carga de até 1 MiB; PCM limitado a 1 s/pedido | Uma solicitação por vez. Início do processo em 3 s, preparação em até 120 s, resposta de áudio em 30 s, EOF em 60 s. Falha de versão, tamanho, sequência ou prazo encerra o auxiliar. |
| PortAudio | Ring mono SPSC de 2 s | Callback sem alocação e sem inferência. Atraso esgotado, overflow ou salto do relógio ADC encerra a sessão e descarta o restante. |
| SDI | Até 32 pacotes, relógio DeckLink a 48 kHz | A cópia do canal ocorre no callback. Tempo ou formato descontínuo encerra a sessão. |
| Publicação | Até 32 finais ordenados | Um final com rótulo pendente aguarda até o prazo, preservando a ordem. Uma atualização só alcança o par (ID do final, índice da palavra) ainda pendente. Na ABI atual o final já contém a última atribuição disponível. EOF libera o restante. |
| Saída | Até 8 legendas; validade padrão de 10 s | Sob sobrecarga, cancela a escrita em curso, descarta a fila e reinicia a tela. Reconexão é manual. O início do envio descarta um enunciado que atravesse o instante de ativação. |
| Tela e diagnóstico | Último provisório e nível; 128 eventos de tela; histórico visual de 250 parágrafos | A interface consome eventos a cada 50 ms, independentemente da captura e inferência. O log de operação gira a 256 KiB, com 1 a 30 cópias. |

O campo `sourceFrame` identifica o frame do dispositivo ou WAV. `first` é relativo à sessão; ambos usam a taxa de entrada. Uma nova sessão reinicia os contadores e o cache de locutores. O atraso indicado soma a diferença entre mídia entregue e mídia decodificada ao atraso conhecido da fonte. A fila de transporte e o decoder físico acrescentam latência que exige medição no destino.

ASR, diarização e normalização executam no auxiliar. A etapa de ITN recebe palavras finais de um único turno e usa os links Token/Word do Sparrowhawk. O normalizador aceita uma reescrita quando os tokens de origem coincidem exatamente, preserva o intervalo pelos índices inclusivos `sourceFirst/sourceLast`, recompõe a pontuação final e conserva a grafia original nos demais casos. Um trecho que encosta numa troca de locutor ou termina numa expressão aberta conserva o texto falado. As classes são sondadas com exemplos em cada carregamento. O perfil local grava sete classes validadas no evento ready e o tempo de normalização por final em `itnUs`.

O adaptador não infere confiança de diarização a partir da confiança lexical. A ABI entrega um identificador primário ou zero por palavra, sem vetor de probabilidades ou segundo locutor. A aplicação reproduz essa capacidade. O renderizador provisório substitui o texto completo. O fim de enunciado (silêncio ou limite do perfil) confirma o texto. O encerramento natural drena o último resultado; a interrupção pelo operador cancela conteúdo pendente.
