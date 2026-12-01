# Regras de contribuição

Padrão baseado na [Conventional Commits 1.0.0](https://www.conventionalcommits.org/pt-br/v1.0.0/) para padronizar as mensagens de commit.

## Branches e tags

- Faça todo o desenvolvimento em uma branch de desenvolvimento. Use a `main` para integrar alterações concluídas.
- A `main` deve sempre apontar para um commit com tag de versão. A cada integração, atribua uma tag ao commit resultante seguindo o versionamento semântico descrito abaixo.

## Estrutura do commit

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

## Prefixos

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

## Créditos de IA

Se a IA fez ou orientou alguma alteração, mantenha a autoria registrada pelo Git e acrescente os créditos ao fim da mensagem, após uma linha em branco.

- `AI-Model` é obrigatório nesses commits. Use o nome oficial e a versão, quando conhecida. Use `AI-Model: unknown` se o modelo for desconhecido. Registre um rodapé por modelo utilizado.
- `Chat-Ref` é opcional. Se incluído, use a URL original da conversa, preferencialmente privada e livre de credenciais ou outros dados sensíveis.

```text
docs: atualizar instruções de instalação

AI-Model: GPT-6.2
```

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
