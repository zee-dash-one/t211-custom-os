# Assistente de IA no tablet (conversa com agentes do servidor) — rascunho para aprovação

Data: 17/12/2026 · Status: **depois** (decisão do Hil: antes vêm teclado, terminal e dashboard). Este texto só registra o que ele pediu e uma
proposta de arquitetura para ele aprovar. Nada foi construído.

## Intenção e porquê
O Hil quer, no tablet, um **auxiliar de IA que vem do servidor**: ele digita (teclado virtual) e um agente responde. O tablet não roda
modelo nenhum; ele só mostra a conversa. O servidor já tem os agentes.

## O que o Hil decidiu
- **MALICE é o padrão**; os **outros agentes aparecem numa lista** para ele escolher.
- É "só uma chamada com respostas": o tablet **não** executa ferramentas do agente.
- **Guardar o histórico recente** da conversa e um **resumo do que é mais antigo**, enviados como **contexto** ao agente.
- **Quem resume o passado são os próprios agentes**.

## Metas
- Conversa fluida em português, com o teclado novo (variantes, fn, cópias) e o histórico de cópias integrado.
- Trocar de agente no meio da conversa **sem perder o fio** (o histórico é do Hil, não do agente).
- Mostrar, junto de cada agente, o que ele tem de limite (a tela Agentes do mockup já mostra: tokens em janelas, requisições por dia).

## Não-metas
- O tablet **não** dispara ações no servidor (deploy, reiniciar, editar projeto). Se o agente sugerir uma ação, ela vira **proposta no cockpit**
  para o Hil aprovar fora do tablet.
- Sem voz por enquanto (o microfone do aparelho ainda nem funciona).

## Anti-metas
- Token ou segredo guardado no tablet. Porta pública. Qualquer um que pegue o aparelho falando com um agente que tenha poder de ação.

## O que já existe e muda o desenho (verificado nos docs do cockpit)
- O cockpit **já cadastra agentes** (tipos fechados: OpenCode, Claude, Codex, Gemini, Antigravity, Grok Build, **MALICE**) com modelo e esforço
  configuráveis, e dá **token por agente** (`/api/agents`). Escrita exige autenticação.
- Os **jobs `run_agent` são assíncronos e passam por aprovação** (runner de 1 min, prompt até 4000 caracteres, lista claude/codex/gemini/
  opencode/agy). **Não servem para conversa.** A MALICE roda à parte, no container `malice-hermes` (Hermes), com trava de aprovação nas ações.
- O cockpit **já usa o padrão "resumo rolante escrito pelo agente"** na memória de mudanças dos projetos (acima de 30 registros).
  Aqui é a mesma ideia aplicada à conversa.

## Abordagens
| | Como | Custo |
|---|---|---|
| **A. Cockpit como porta da conversa (recomendada)** | O tablet fala só com o cockpit; ele guarda o histórico, monta o contexto e chama o agente escolhido por um adaptador. | Novo módulo no z-cockpit; um adaptador por tipo de agente. |
| B. Tablet fala direto com cada agente | Sem módulo novo no servidor. | Segredos e N adaptadores no aparelho de baixa confiança; histórico preso ao tablet. **Descartada.** |
| C. Reaproveitar os jobs `run_agent` | Já existe. | Assíncrono + aprovação a cada mensagem. **Descartada.** |

## Desenho proposto (A)
- **Tela "Assistente" no tablet**: conversa + seletor de agente em chips (MALICE já marcado, com o limite restante). A lista vem de `/api/agents`
  (só agentes ligados e com modo conversa). Abre atrás do **PIN**.
- **Cockpit — conversas** (no banco único do cockpit): `conversa` (agente atual, início), `turno` (papel, texto, hora, tokens) e `resumo`
  (conversa, até qual turno cobre, texto, **gerado por qual agente**, hora). Rotas novas, por exemplo `POST /api/chat`,
  `GET /api/chat/conversas`, `GET /api/chat/conversas/{id}`.
- **Contexto enviado ao agente** = instruções fixas curtas + **resumo rolante** + **últimos K turnos** (padrão 10) + a mensagem nova.
  K e o orçamento de tokens são **configuráveis por agente** (limites do Hil, nunca fixos no código).
- **Resumir**: quando os turnos fora da janela passam de N (padrão 20) ou de um teto de tokens, o cockpit pede a um agente um resumo
  (resumo anterior + turnos antigos). Por padrão o **próprio agente da conversa**; o Hil pode escolher um mais barato. Os turnos resumidos
  ficam arquivados (só leitura) e saem do contexto.
- **Adaptador por tipo** com uma interface única: `responder(contexto, mensagem) → texto`, **sempre em modo só-conversa (sem ferramentas)**.
- **Segurança**: token próprio do tablet (`tablet-assistente`), **só para conversa**, revogável; tudo pela tailnet/LAN, nunca pela internet;
  o histórico mora no servidor (o tablet guarda só a conversa aberta, em cache). Respeitar o limite de cada agente (MALICE ~2.000 requisições/dia).

## Perguntas em aberto
1. **Como chamar a MALICE de forma síncrona?** (API do Hermes? algum endpoint de chat que já exista?) — investigar antes de desenhar o adaptador.
2. Uma conversa única do Hil que troca de agente, ou **uma conversa por agente**? (a proposta é a primeira.)
3. O resumo pode ser **visto e editado** pelo Hil na tela?
4. Retenção: guardar quanto tempo? Botão de apagar conversa?
5. Quais agentes entram na lista no começo?
6. Resposta em pedaços (streaming) quando o adaptador suportar, ou só "digitando…" e a resposta inteira?
