# Regras de Commit

Este projeto adota o padrão baseado na [Conventional Commits 1.0.0](https://www.conventionalcommits.org/pt-br/v1.0.0/) para padronizar as mensagens de commit.

## Estrutura

```text
<tipo>[(escopo)][!]: <descrição>

[corpo opcional]

[rodapé(s) opcional(is)]
```

- **Tipo:** obrigatório, em inglês e letras minúsculas.
- **Escopo:** opcional, entre parênteses, identifica o módulo ou componente afetado.
- **Descrição:** obrigatória, em português do Brasil (PT-BR), clara e objetiva.
- **Corpo:** opcional, em PT-BR, separado da descrição por uma linha em branco.
- **Rodapé:** opcional, exceto pela identificação de IA quando aplicável. Textos em PT-BR, preservando identificadores em inglês, nomes oficiais, URLs e valores técnicos.

## Prefixos principais

| Prefixo | Finalidade |
| --- | --- |
| `feat:` | Adição de uma nova funcionalidade. |
| `fix:` | Correção de bugs. |
| `docs:` | Alterações na documentação. |
| `style:` | Formatação de código, sem alterar sua lógica. |
| `refactor:` | Reestruturação de código sem alterar seu comportamento. |
| `perf:` | Melhorias de desempenho. |
| `test:` | Adição ou correção de testes. |
| `build:` | Alterações no sistema de build ou dependências. |
| `ci:` | Alterações na integração e entrega contínuas. |
| `chore:` | Tarefas de manutenção geral do projeto. |
| `revert:` | Reversão de um commit anterior. |

## Alterações incompatíveis (Breaking Changes)

Utilize `!` imediatamente antes dos dois-pontos ou o rodapé `BREAKING CHANGE:` para sinalizar uma alteração que quebra a compatibilidade com versões anteriores.

```text
feat(api)!: remover endpoints obsoletos

BREAKING CHANGE: os endpoints antigos não estão mais disponíveis.
```

## Relação com versionamento semântico (SemVer)

- **MAJOR** — Breaking Changes (`!` ou `BREAKING CHANGE:`), independentemente do tipo.
- **MINOR** — Novas funcionalidades (`feat:`), sem quebra de compatibilidade.
- **PATCH** — Correções (`fix:`), sem quebra de compatibilidade.

Os demais prefixos não possuem impacto obrigatório no versionamento, salvo quando sinalizam uma alteração incompatível.

## Identificação e rastreabilidade de IA

Todo commit que contenha alterações realizadas ou orientadas por inteligência artificial deve registrar a participação da IA nos rodapés da mensagem.

| Rodapé | Finalidade | Obrigatoriedade |
| --- | --- | --- |
| `AI-Model:` | Nome e versão do modelo utilizado. | Obrigatório quando houver participação de IA. |
| `AI-Provider:` | Provedor responsável pelo modelo. | Quando identificável. |
| `Chat-Ref:` | URL da conversa que originou a alteração. | Quando disponível. |

### Regras de identificação

- Informar o nome e a versão exata do modelo, quando conhecidos.
- Preservar os nomes oficiais dos modelos e provedores.
- Informar variantes ou codinomes somente quando confirmados.
- Utilizar `AI-Model: unknown` quando não for possível identificar o modelo.
- Omitir `AI-Provider:` quando o provedor não for identificável.
- Omitir `Chat-Ref:` quando a URL não estiver disponível.
- Nunca inventar modelos, versões, codinomes, identificadores ou URLs.
- Se mais de um modelo participar da alteração, repetir o rodapé `AI-Model:` para cada modelo, acompanhando-o dos demais rodapés aplicáveis.
- Preferir a URL original e privada da conversa. Não criar links públicos automaticamente nem incluir credenciais, tokens ou informações sensíveis.
- Separar os rodapés da descrição ou do corpo por uma linha em branco.
- Não modificar a autoria humana registrada pelo Git apenas para atribuir crédito à IA.
- Quando não houver participação de IA, não incluir esses rodapés.

Esses rodapés são extensões personalizadas do projeto, compatíveis com Conventional Commits, e não alteram o versionamento semântico.

### Exemplo de commit com participação de IA

```text
feat(auth): implementar autenticação JWT

Adicionar validação de tokens e controle de expiração das sessões.

AI-Model: GPT-6.2
AI-Provider: OpenAI
```

Quando a URL da conversa estiver disponível, acrescentar `Chat-Ref:` seguido da URL real. Não registrar URLs fictícias nem marcadores de preenchimento em commits reais.

## Boas práticas

- Utilize um espaço após os dois-pontos.
- Escreva descrições objetivas, preferencialmente com verbos no infinitivo e sem ponto final.
- Mantenha cada commit focado em uma alteração lógica.
- Utilize o corpo para explicar o motivo e o contexto da alteração quando necessário.
- Evite mensagens vagas, como `atualizações` ou `alterações diversas`.

## Exemplos

```text
feat(auth): adicionar autenticação com JWT
fix(api): corrigir falha de conexão
docs(readme): atualizar instruções de instalação
style: corrigir indentação do código
refactor(core): simplificar tratamento de eventos
perf(database): otimizar consultas SQL
test(auth): adicionar testes de autenticação
build: atualizar configuração de compilação
ci: configurar execução automática dos testes
chore: organizar arquivos do projeto
revert: reverter alteração na autenticação
```

### Exemplo com corpo e rodapé

```text
fix(auth): corrigir expiração prematura da sessão

Ajusta a validação do token para respeitar o tempo de expiração
configurado e evitar encerramentos indevidos da sessão.

Refs: #42
```
