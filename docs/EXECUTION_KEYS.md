# Execução, pausa e passo — revisão de 12/11/2026

Esta revisão substitui o botão combinado Pausa/Passo da entrega 7C e o antigo F6 para parada.

## Barra

**Abrir / Salvar / Executar-Pausar-Continuar (F5) / Passo (F8) / Parar (F12)**.

| Estado | Botão F5 | Passo F8 | Parar F12 |
| --- | --- | --- | --- |
| Parado/erro | Executar: inicia um Runtime novo | Pausa antes da primeira instrução executável da Inicialização ou do ciclo 0 | Sem execução para encerrar |
| Executando | Pausar: solicita pausa antes da próxima instrução executável | Desabilitado; F8 não solicita pausa | Encerra e libera as saídas |
| Pausado | Continuar: retoma o mesmo Runtime, preservando variáveis | Avança uma instrução, entrando em rotinas BASIC | Encerra e libera as saídas |

O botão F5 muda o texto, ícone e função. Executar/Continuar usam verde; Pausar usa âmbar. Enquanto a pausa é solicitada, mostra Pausando e não aceita uma segunda alternância antes da confirmação do depurador. O botão Passo é separado e não contém a função de pausa.

Quando pausado, Shift+F8 executa passo por cima e Ctrl+F8 termina a rotina atual. O acorde reconhecido é mantido até o release de F8, mesmo se Shift/Ctrl for solto primeiro; não há queda para um F8 simples. Acrescentar modificadores incompatíveis ou mudar foco/estado cancela a ação pendente. Detalhes: DEBUG_DEPTH_STEPS.md.

Enquanto a Inicialização está pausada, **1 ciclo** termina essa fase e para antes do ciclo 0. Veja [Inicialização e escopos](INITIALIZATION.md).

## Ação ao soltar a tecla

Os comandos locais **F5, F8 e F12** são executados somente no release real de um pressionamento reconhecido dentro da IDE. Key-down apenas arma o comando; não executa a ação.

- Autorrepetição de press/release é ignorada.
- Um release sem press anterior não dispara ação.
- Manter F5 pressionado não alterna repetidamente entre executar/pausar/continuar.
- Manter F8 pressionado não percorre várias instruções.
- Perda de ativação/foco da janela ou mudança de estado da execução durante o pressionamento cancela a ação armada. Um breakpoint atingido enquanto F5 está mantido não se transforma em um continuar involuntário ao soltar.
- Diálogos modais e outras janelas não acionam os comandos locais.
- Modificadores não transformam outros acordes em comandos locais. F6 deixou de parar.

Cliques dos botões continuam usando o sinal clicked normal do Qt, disparado na liberação do mouse, sem autorrepetição.

Ctrl+Alt+F12 continua sendo a parada global existente do Windows, independente dos comandos locais, com seu acionamento imediato por hotkey.

## Contratos preservados

Pausa mantém as saídas do último ciclo publicado e o snapshot congelado. F12 libera as saídas. O tempo parado é excluído do orçamento; o descanso mínimo de 1 ms continua após todo o trabalho de cada ciclo concluído. DLLs continuam síncronas: uma chamada em andamento deve retornar antes de atingir a próxima parada BASIC ou concluir Stop.

## Verificação

A suíte de teclas cobre press sem ação, release único, tecla mantida/autorrepetição, release órfão, mudança de estado, perda de ativação, modificadores e isolamento modal. O smoke da IDE verifica as transições reais de F5, F8 sem pausa durante execução, um passo por release de F8, F6 sem parada e Stop somente no release de F12.

A conferência nativa na DELL também usou SendInput com F5/F8/F12 mantidos por 1 segundo: iniciar, pausar, avançar uma única instrução, continuar e parar. O tratamento distingue a passagem do evento por QWindow e sua entrega ao QWidget, preservando a trava até o release correto.
