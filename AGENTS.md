# Instruções do repositório Escutenus Live

O Escutenus Live é uma aplicação desktop de legendagem ao vivo em português
brasileiro para Windows e Linux.

Siga o [CONTRIBUTING.md](CONTRIBUTING.md) para trabalhar com branches,
registrar commits e criar tags de versão.

## Desenvolvimento

- Trabalhe em etapas verificáveis e mantenha o projeto compilável e testável
  a cada etapa. Priorize estabilidade, legibilidade, manutenção e operação
  contínua.
- Preserve a responsividade da interface durante a captura e a inferência.
- Respeite os limites entre os módulos. Use as interfaces de fontes de áudio,
  motor de fala e destinos de legenda para permitir testes sem equipamento
  físico.
- Inclua em cada build a versão do Escutenus Live e o hash do commit Git
  usado na compilação. Derive a versão das releases da tag correspondente.
  Exiba a versão e o hash na tela Sobre e no diagnóstico.
- Ao alterar uma dependência de inferência, registre o commit, os patches, as
  opções de build, as versões dos modelos e os hashes dos binários distribuídos.
  Documente as licenças e condições de distribuição dos artefatos afetados.

## Operação e dados

- Mantenha a operação local e utilizável sem internet após a preparação das
  dependências, dos modelos e das gramáticas. Mantenha áudio e transcrições
  no ambiente local durante a operação.
- Mantenha a gravação de áudio e vídeo desativada por padrão. Informe quando
  os logs contiverem texto transcrito.
- Preserve os arquivos de referência originais e registre suas versões e
  permissões de uso. Use cópias derivadas para conversões.

## Verificação e relato

- Para consultar WER, use `python3 tools/wer.py reports/<execucao>`. Reaproveite
  a execução quando o objetivo for consultar o resultado ou experimentar um
  limite. Execute o benchmark para medir outra versão, configuração ou amostra.
- Leve para a conversa o WER, N/S/D/I, o resultado do limite quando houver e
  o caminho do relatório. Para investigar uma divergência, abra localmente
  a variante e o trecho necessário. Uma linha de JSON pode conter toda a
  transcrição. Os comandos e os arquivos de contexto estão em [docs/testes.md](docs/testes.md).
- Use testes rápidos sem modelos para mudanças que possam ser verificadas
  dessa forma. Use WAV, fontes simuladas e o simulador Evertz nos testes de
  integração adequados.
- Registre o que foi executado, as versões utilizadas, os resultados observados
  e as etapas pendentes por falta de referência, modelo, gramática ou hardware.
- Identifique o ambiente em que cada resultado foi observado. Relate o
  resultado do simulador como validação em loopback e a conexão TCP como
  conectividade de rede. Confirme a inserção e a recepção de legendas na cadeia
  física, assim como o desempenho de produção, por testes no ambiente de destino.
