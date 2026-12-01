# Escutenus Live

Estação de legendagem local em português brasileiro para Qt 6. Nesta variante, a primeira prévia usa o idioma pt-PT do Nemotron. Os caminhos de modelos e as demais configurações são aproveitados da instalação existente. A escolha feita em **Configuração e instalação → Idioma** fica salva em preferências próprias desta variante. Na linha de comando, o campo `language` do JSON tem prioridade sobre o padrão pt-PT.

A prévia exibe hipóteses de fala em streaming. O envio opcional publica os finais com locutores anônimos e texto normalizado em CEA-608 por Control-A/TCP.

- [Instalação, operação e compilação](docs/instalacao.md)
- [Arquitetura e protocolo](docs/arquitetura.md)
- [Testes, simulador e benchmark](docs/testes.md)
- [Validação e limitações observadas](docs/validacao.md)
- [Proveniência, modelos e licenças](docs/licencas.md)

Para uma sessão local com os modelos já preparados:

```sh
build/live/escutenus-live --config sessao.json
```

Exemplo de configuração para reprodução de referência:

```json
{
  "schema": 1,
  "source": "wav",
  "wav": "tests/fixtures/audio/referencia_01/audio.wav",
  "channel": 1,
  "asr": "/modelos/asr.gguf",
  "diar": "/modelos/diar.gguf",
  "grammar": "/modelos/pt",
  "language": "pt-BR",
  "endpointMs": 800,
  "segmentMs": 8000,
  "speakerWaitMs": 250,
  "host": "127.0.0.1",
  "port": 19084,
  "service": 1,
  "rows": 2
}
```

O caminho `grammar` vazio preserva o texto falado. **Iniciar envio** ativa o transporte na interface. Na linha de comando a ativação exige `--send`. O simulador e o benchmark produzem arquivos locais com transcrições.
