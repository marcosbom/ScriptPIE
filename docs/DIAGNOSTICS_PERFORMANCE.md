# Diagnósticos Unicode e desempenho da execução

## Localização dos erros

A tabela Erros mostra **Aba, Linha, Coluna, Erro e Descrição**. Clicar na linha abre o documento correto e posiciona o cursor na origem; a descrição completa permanece no tooltip. O Log registra aba, linha, coluna e código.

O Core continua fornecendo colunas em bytes UTF-8, base 1. A IDE converte essas posições para offsets UTF-16 do QTextDocument sem cortar um par de surrogates. Diagnósticos e linha de execução usam a mesma conversão.

A coluna apresentada na tabela e no rodapé conta grafemas Unicode; acentos combinantes e emojis não são contados como vários bytes. Tab avança para a próxima parada de quatro colunas. A coluna original em bytes é preservada nos metadados/tooltip de localização. Err.Column e o contrato do Core não foram alterados.

## Aba Desempenho

A nova aba inferior acompanha os ciclos concluídos e apresenta:

- Trabalho do último ciclo, média e máximo desde Executar.
- P95 das últimas até 256 amostras, pelo método nearest-rank.
- Custos de captura, script/DLL, publicação e preparação do monitor/Log.
- Última espera real e tempo acumulado de pausa/inspeção.
- Ciclos concluídos, ciclos sem folga para o alvo e taxa usada na medição.
- Fase e mensagem da última falha da execução.

A barra de status chama o custo de **Trabalho**, para distingui-lo do intervalo real entre ciclos. Seu tooltip resume média, máximo e P95. Ao encerrar, o Log registra o resumo da execução e, se houver falha, sua fase.

## Definições

**Trabalho:** tempo de parede observado entre a captura e a preparação do monitor, incluindo execução BASIC, chamadas DLL e publicação. Exclui a espera do agendador e as visitas que efetivamente pausam no depurador, inclusive a inspeção. Não é uma porcentagem de CPU nem um profiler por rotina. O custo da renderização da UI, em outra thread, não é atribuído a uma etapa do worker.

**Script + DLL:** execução do Runtime sem a pausa do depurador. O tempo de DLL é medido como custo real do ciclo, embora continue excluído do orçamento cooperativo do interpretador.

**Monitor e Log:** preparação dos snapshots e mensagens no worker; a contabilidade estatística e o commit final do snapshot acrescentam uma pequena sobrecarga. O descanso mínimo é calculado depois de todo esse trabalho, preservando o piso real de 1 ms.

**Ciclos sem folga:** quantidade de ciclos cujo trabalho medido + descanso mínimo de 1 ms excede o período do FPS alvo. É um indicador de custo para a taxa escolhida, não uma contagem de toda variação de agendamento do Windows. Máximo (0) não possui um período fixo para essa contagem.

**FPS efetivo:** medição do worker em janelas de aproximadamente 500 ms ativos. Pausas manuais não derrubam artificialmente essa taxa. System.Interval/DeltaTimer continuam informando o intervalo real do script, incluindo o tempo de pausa ao chegar ao próximo ciclo.

**P95:** custo abaixo do qual ficam pelo menos 95% das amostras da janela. É atualizado periodicamente, ao pausar e ao encerrar; não há ordenação das 256 amostras a cada ciclo.

As medições reiniciam em cada execução e ficam disponíveis após Stop. A pausa conserva os custos do último ciclo concluído; o tempo de pausa continua avançando para inspeção. Ciclos interrompidos antes da publicação não entram na amostragem de ciclos concluídos.

## Contratos preservados

O agendamento continua sem catch-up e mantém espera real mínima de 1 ms depois de todo o trabalho. Stop continua interrompendo a espera e aguarda DLL síncrona em andamento. A publicação de saídas e os snapshots do depurador mantêm seus contratos. O orçamento BASIC continua sendo 50.000 avaliações/instruções e 15 ms cooperativos, com exclusões nativas/de pausa já definidas.

Esta entrega cobre os itens 3, 4 e 5 da revisão da IDE. O avanço por chamadas foi entregue posteriormente em Shift+F8/Ctrl+F8, conforme DEBUG_DEPTH_STEPS.md. Pilha de chamadas e breakpoints condicionais continuam fora do escopo solicitado.

## Conferência visual

Na DELL, um erro após acentos, emoji e acento combinante mostrou a mesma coluna 34 na tabela e no rodapé, com navegação para a divisão por zero. Uma chamada Declare/Sleep de 20 ms, com alvo de 100 FPS, apareceu como aproximadamente 20 ms em Script + DLL e como ciclos sem folga, mantendo a espera real de pelo menos 1 ms entre ciclos concluídos. Durante a pausa, os custos ficaram congelados enquanto o contador de pausa avançou.
