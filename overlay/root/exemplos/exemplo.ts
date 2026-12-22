// Exemplo para testar o zver
interface Pessoa { nome: string; idade?: number }
type Id = string | number;
enum Cor { Verde, Azul }
export function ola(p: Pessoa, id: Id = 1): string {
  const msg = `oi ${p.nome}`;
  return msg as string; // fim
}
