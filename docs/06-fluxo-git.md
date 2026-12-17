# 06 — Fluxo de git (gitflow enxuto)

Decidido com o Hil em 17/12/2026. Poucas regras, para o projeto não travar em burocracia.

- **`main`** é sempre estável: o que está nela já foi provado (testes e, quando for o caso, no aparelho). Só documentação pequena entra direto.
- **`feature/<nome>`** e **`fix/<nome>`** saem da `main`, um por assunto, com o nome em minúsculas e hífens. Exemplo: `feature/teclado-terminal-real`.
- **Commits**: `tipo(escopo): resumo curto em português`, sem ponto final. Tipos: `feat`, `fix`, `docs`, `refactor`, `test`, `chore`.
  **Sem linha de assinatura** (nada de `Co-Authored-By`).
- **Antes de cada commit**, a varredura local de segredos (`~/t211-backup/scan-segredos.sh <arquivos>`). O script fica **fora do git**, porque contém os padrões sensíveis.
- **Subir o branch** ao GitHub a cada tarefa concluída.
- **Juntar na `main`**: `git merge --no-ff`, só com o ok do Hil e depois de provar. Apagar o branch em seguida. Marcar a `main` com a tag `aparelho-AAAA-MM-DD` quando o que está nela foi instalado e provado no tablet.
- **Não reescrever histórico já enviado**. A única exceção é vazamento de segredo: trocar só o commit afetado, enviar com `--force-with-lease` e contar ao Hil.
