# IDE — refinamento de layout 7B

Entrega de 12/11/2026, complementar aos atalhos e ao depurador 7A.

Na revisão de 02/12, **Novo projeto** (Ctrl+N) foi acrescentado antes de Abrir e a aba **Funções e Procedimentos** passou a ter somente o editor e a exportação `.spi` no rodapé. Os seletores de arquivo e rotinas foram removidos. Veja [Código do projeto](PROJECT_CODE.md).

## Monitor (Watch): valores longos

Expressão e Valor dividem a largura disponível do Watch, sem dimensionar a coluna pelo maior texto encontrado. Um caminho ou String longa não espreme os nomes nem cria rolagem horizontal. Os valores continuam alinhados à direita e são abreviados visualmente com reticências à esquerda, preservando o final do texto. O valor completo permanece no modelo e pode ser consultado pelo tooltip; nomes de expressões também têm tooltip completo. As linhas não quebram o texto.

## Barra de comandos e controles da janela

A partir da revisão de menu (`1.3.x`), o topo é dividido em duas faixas limpas:

- **Faixa 1 — Barra de título + Menu integrado:** logo + `ScriptPIE`, menu principal (**Arquivo**, **Editar**, **Projeto**, **Executar**, **Ajuda**), nome/versão do projeto na área arrastável e controles da janela (Minimizar, Maximizar/Restaurar, Fechar).
- **Faixa 2 — Barra de execução:** botões grandes exclusivos para controle de execução (**Executar/Pausar/Continuar (F5)**, **Passo (F8)**, **Parar (F12)**), seletor de **FPS** (`30/60/90/120/Máximo`) e indicador de estado (`Parado`/`Executando`/`Pausado`). Os comandos locais de execução continuam agindo ao soltar a tecla, conforme `EXECUTION_KEYS.md`.

Principais recursos do menu principal:
- **Arquivo:** Novo (`Ctrl+N`), Abrir (`Ctrl+O`), **Recentes** (até 10 últimos `.spie` em `data/recent.json`), **Exemplos** (recria recursivamente a estrutura de pastas de `examples/` com os `*.spie` como itens finais), Salvar (`Ctrl+S`), Salvar como… (`Ctrl+Shift+S`), Exportar Funções como `.spi`…, Abrir pasta do projeto e Sair.
- **Editar:** Desfazer/Refazer, Recortar/Copiar/Colar/Selecionar tudo, Localizar (`Ctrl+F`/`F3`/`Shift+F3`), Formatar e indentar (`Ctrl+T`) e Ir para declaração (`Shift+F2`).
- **Projeto:** **Propriedades… (`Alt+Enter`)** abre as abas Geral e Dependências. Salve o `.spie` para gravar as mudanças no projeto. **Gerenciar Bibliotecas e Includes (`.spx` / `.spi`)…** continua sendo a tela de importação e gerenciamento de arquivos.
- **Executar:** Executar/Pausar (`F5`), Passo para dentro (`F8`), Passar por cima (`Shift+F8`), Sair da rotina (`Ctrl+F8`), Avançar 1 ciclo, Parar (`F12`), Breakpoint (`F9`) e Limpar Saída (Log).
- **Ajuda:** **Navegador de Objetos (`F2`)** e **Documentação Interativa (`F1`)** em janela flutuante independente com 2 abas (minimizável/maximizável/movível entre monitores, com busca em objetos integrados, `.spx`, projeto atual e árvore de guias de `docs/`), Abrir pasta de Documentação (`docs/`), Atalhos de Teclado… e **Sobre o ScriptPIE…**.

## Interface

- Velocidade: **30, 60, 90, 120 FPS e Máximo**.
- FPS e Rotinas usam a mesma lista escura, aberta imediatamente abaixo do campo, com a largura do campo. A seleção atual não desloca o popup sobre o controle. Não há faixas vazias superiores/inferiores.
- A lista mostra até 12 linhas; listas maiores podem ser roladas. A altura é limitada pelo espaço disponível abaixo do campo na tela.
- Ctrl+F tem botão **X** de 28 × 28 pixels, centralizado e legível. X ou Escape fecha a busca.
- O painel inferior pertence somente à coluna central do código. Tem proporção inicial compacta, ajustável pelo divisor.
- **Saída (Log)** contém o log; **Erros** contém a tabela de diagnósticos; **Depuração (Debug)** contém as variáveis. A tabela de erros não é duplicada dentro da página Log.
- Diagnósticos selecionam a aba Erros e a posição correspondente no código. A mensagem resumida continua registrada no log.
- As colunas laterais ocupam a altura completa, ampliando a área de Ajuda Contextual e do Watch.

## FPS e persistência

Cada item do combo possui o valor numérico da frequência, independente da posição visual. Máximo corresponde a `System.FPS = 0`. Todos os modos conservam o descanso mínimo real de 1 ms depois de todo o trabalho do ciclo. O script continua podendo definir `System.FPS`; o combo determina a taxa inicial de cada execução.

O projeto `.spie` usa [o formato v3](PROJECT_FORMAT.md), com campos opcionais:

- `fps`: 30, 60, 90, 120 ou 0;
- `layoutVersion`: 2, para identificar a hierarquia dos divisores;
- `properties`: nome, função, descrição e dependências selecionadas no projeto.

Uma frequência ausente ou fora das opções do combo usa 60 FPS. As proporções padrão são usadas quando o arquivo não tem o estado aplicável dos divisores.

Os textos das três abas, Watch e breakpoints são preservados. O salvamento é atômico; o ZIP contém a pasta `data` vazia, sem a sessão do usuário.

## Verificação

A regressão do Watch usa o caminho real retornado pelo exemplo Declare/DLL para verificar espaço preservado para os nomes, colunas contidas no viewport e valor/tooltip completos. A conferência visual inclui uma String de 1.036 caracteres, valores curtos e negativos, tooltip do caminho e redução da coluna lateral até a largura mínima, mantendo reticências à esquerda.

A barra de comandos foi conferida visualmente na DELL, inclusive com janela reduzida: ordem Abrir/Salvar/Executar/Parar, ícones e tooltips, hover dos quatro comandos e dos três controles da janela. Os cliques em Abrir/Salvar abriram os diálogos corretos; o salvamento em projeto de teste e Ctrl+S foram confirmados pelo arquivo/log. Ctrl+O abriu o diálogo de projeto. Executar/Parar e o fechamento pela janela também foram exercitados em sessão isolada.

O smoke integrado verifica geometria dos dois popups com primeiro/último item selecionados, ausência de margens vazias, altura da ajuda, hierarquia e altura compacta das abas, X e fechamento da busca. Também confere roundtrip de 90/Máximo e leitura de todos os quatro índices legados, seleção automática de Erros e execução medida em 30/60/90/120 FPS.

A conferência visual na DELL confirmou as listas escuras sob FPS e Rotinas, 90 FPS/Máximo, busca com X legível, Log independente e Ajuda Contextual até a base da coluna. A sessão usada nessa conferência é isolada da sessão portátil do usuário.

Os relatórios completos acompanham a distribuição em `docs/verification.json`; a verificação do ZIP extraído fica em `build/portable-verification.json` no projeto.
