# Janela persistente e snippets com campos

## Janela

A IDE lembra a posição, o tamanho normal e o estado maximizado. Ao reabrir maximizada, Restaurar retorna às dimensões normais anteriores. Minimizar não substitui a preferência normal/maximizada por uma abertura minimizada.

As alterações são gravadas atomicamente, com debounce de 500 ms e confirmação no fechamento, em `data/window.json`. Esse arquivo pertence à IDE portátil e é independente do projeto: abrir outro `.spie` não muda a posição da janela. Instalações antigas sem o arquivo continuam usando os valores iniciais. Dados inválidos são ignorados; posições de um monitor ausente são ajustadas à área disponível, preservando acesso à janela e seus limites mínimos.

Nos testes com `SCRIPTPIE_TEST_SESSION`, a posição é salva em `<sessão de teste>.window.json`, isolada das configurações do usuário. A distribuição ZIP continua contendo somente `data` vazia, sem geometria ou sessão pessoais.

## Snippets com campos

Os botões existentes passam a selecionar o primeiro campo editável ao inserir o bloco. Os campos têm destaque visual e nomes repetidos dentro do mesmo snippet acompanham a edição.

| Comando | Efeito |
| --- | --- |
| Digitar ou colar | Substitui/edita o campo selecionado; suas ocorrências ligadas são atualizadas. |
| Tab | Seleciona o próximo campo. Depois do último, encerra o modo de campos e posiciona o cursor no final do bloco. |
| Shift+Tab | Retorna ao campo anterior. No primeiro, permanece nele. |
| Esc | Encerra a edição de campos, mantendo o código inserido. |
| Undo/Redo | Opera sobre código normal e encerra a sessão de campos, evitando posições antigas. |

Exemplo de For: nome do índice → início → fim → corpo. Renomear o índice ajusta a declaração, o For e o Next do bloco inserido. Em Array, o nome acompanha as referências; em Sub/Function, parâmetros usados no corpo acompanham seus campos; em On Error, os destinos e rótulos permanecem ligados.

Os campos são locais ao snippet inserido: não é uma refatoração de referências em outras partes do projeto. Selecionar ou editar fora dos campos encerra o modo. Outro snippet, carregamento de projeto ou início da execução também encerra a sessão anterior. O código salvo contém somente BASIC comum, sem marcadores de template.

A inserção respeita a indentação do ponto atual e inicia uma nova instrução quando o cursor está depois de código existente. Formatação mantém as posições dos campos; colagem de corpo com várias linhas é suportada.

## Convivência com as sugestões

Se a lista de sugestões estiver aberta com um item selecionado, seu Tab tem prioridade: confirma o nome e permanece no campo. O próximo Tab navega para o campo seguinte. Enter e Espaço conservam as regras de confirmação da assistência. Escape fecha primeiro a lista aberta; outro Escape encerra os campos.

Sem campos ativos, Tab e Shift+Tab voltam à indentação normal. O modo somente leitura durante execução/pausa continua impedindo alterações de texto.

## Templates internos

Os templates usam `${1:nome}` para um campo, `${1}` para suas ocorrências ligadas e `${0}` para o cursor final. A expansão usa posições UTF-16 do editor. Os marcadores são removidos antes de inserir o texto e não entram em arquivos `.spie` ou no interpretador.

Os snippets atuais de If, For, While, Do, Select, Const, Array, Sub, Function e On Error foram convertidos mantendo valores padrão executáveis.

## Verificação

As suítes cobrem restauração normal/maximizada, minimizar, ajuste de monitores, arquivo ausente/inválido, campos e ocorrências ligadas, navegação, Undo, colagem, formatação, indentação contextual, somente leitura e prioridade do autocompletar. O smoke da IDE continua compilando/executando os snippets e verificando nomes/rótulos únicos e persistência dos projetos.

A conferência nativa na DELL fechou/reabriu a janela em (40,30), com 1300 × 760, e repetiu o processo maximizada, confirmando o retorno às dimensões normais. O For foi inserido pelo botão, renomeado para indice nas três ocorrências, ajustado para 1 To 3 com Tab/Shift+Tab e executado no depurador, terminando com indice=4.
