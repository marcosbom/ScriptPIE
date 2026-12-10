# Depurador — passar por cima e sair da rotina

Atalhos definidos pelo autor em 13/11/2026. Os dois comandos atuam somente com a execução pausada e são disparados ao soltar F8, com a proteção contra autorrepetição já usada nos controles locais.

| Comando | Atalho | Comportamento |
| --- | --- | --- |
| Entrar / passo normal | F8 | Avança à próxima instrução executável e entra nas rotinas BASIC chamadas. |
| Passar por cima | Shift+F8 | Executa a instrução atual inteira, incluindo suas chamadas, e para no próximo ponto executável da mesma profundidade ou de um chamador. |
| Sair / terminar a rotina | Ctrl+F8 | Executa o restante da rotina atual e para no próximo ponto executável de um chamador, após o retorno. |

F8 parado mantém o bootstrap anterior de um ciclo completo antes da pausa. Shift+F8 e Ctrl+F8 não iniciam execução nem solicitam pausa quando o programa está parado/executando. Para pausar durante execução, use F5. Ctrl+F8 no Loop Principal não tem efeito, pois não há rotina para sair.

## Chamadas e retornos

O filtro usa a profundidade real dos frames, não o nome da rotina. Assim, funciona com chamadas aninhadas e recursão, inclusive quando chamador e chamado têm o mesmo nome.

Se o ponto atual não contém chamada, Shift+F8 equivale ao passo normal até a próxima parada. Se a instrução é a última da rotina, também pode retornar ao chamador. Ctrl+F8 respeita Return, Exit Function/Sub e retorno por atribuição ao nome da Function.

A parada é na próxima **instrução executável**, não necessariamente na próxima linha física. Uma linha com `:` pode conter várias instruções. Se o chamador também terminar imediatamente numa expressão de Return, a execução pode retornar por mais de um frame antes de encontrar uma instrução onde parar. Se a chamada é a última instrução do Loop, a próxima parada pode ser no ciclo seguinte, preservando publicação e descanso normal.

Declarações, inicializadores declarativos e cabeçalhos continuam fora dos pontos de passo. Não são criadas paradas artificiais no End Function/Sub. Chamadas nativas/intrínsecas/DLLs continuam indivisíveis: o controle volta ao BASIC depois do retorno.

## Breakpoints, erros e segurança do controle

Breakpoints existentes continuam tendo prioridade: podem interromper dentro de uma chamada durante Shift+F8 ou durante o término de rotina por Ctrl+F8. A partir dessa nova pausa, o próximo comando usa a posição/profundidade efetivamente atingida.

Tratadores de erro continuam seguindo o fluxo normal. Quando uma chamada falha e o chamador trata o erro, a próxima parada acompanha a continuação executável real. Laços infinitos continuam sujeitos a orçamento/cancelamento; um avanço por profundidade não elimina o limite do interpretador.

O acorde reconhecido no press é mantido até o release de F8. Soltar Shift/Ctrl primeiro não transforma o comando num F8 simples. Autorrepetição, release órfão e mudança de estado/foco não geram passos extras; acrescentar modificadores incompatíveis cancela o disparo. F12 continua encerrando e liberando as saídas; uma DLL síncrona já em andamento deve retornar.

Saídas permanecem publicadas por ciclo, snapshots ficam congelados durante cada pausa e o tempo parado/inspeção permanece fora do orçamento e do custo de trabalho. O descanso mínimo real de 1 ms após o trabalho continua preservado.

## Exemplo e verificação

`examples/Depuracao_Passos.spie` demonstra chamadas BASIC aninhadas sem saídas físicas. F8 entra nas chamadas, Shift+F8 passa por cima e Ctrl+F8 retorna ao chamador.

A suíte dedicada cobre chamadas aninhadas/recursivas, escopo do chamador, Return/Exit Function, instruções na mesma linha, breakpoints durante over/out, erros tratados, DLLs longas, orçamento de laço infinito e Stop. A suíte de teclas e o smoke da IDE exercitam os acordes no release e as transições de abas/linhas selecionadas.

Na DELL, os acordes reais foram mantidos por 1 segundo: Shift+F8 passou pela chamada SomarDobro/Dobro e parou em Resultado++; F8 entrou na chamada aninhada, e Ctrl+F8 retornou primeiro ao Return de SomarDobro (Parcial=6) e depois ao Loop (Resultado=7). As transições mantiveram os escopos e não produziram passos extras.
