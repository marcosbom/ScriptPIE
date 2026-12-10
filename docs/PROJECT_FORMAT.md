# Projeto ScriptPIE — formato .spie v3

A extensão é **.spie**. O arquivo é JSON UTF-8 e usa as três abas e os escopos de [Inicialização](INITIALIZATION.md). A IDE e o runtime atuais leem a versão 3; projetos v1/v2 não são convertidos nem sobrescritos automaticamente.

## Campos

| Campo | Contrato |
| --- | --- |
| format | Obrigatório, texto ScriptPIE. |
| version | Obrigatório, número inteiro 3. Outras versões são recusadas antes de aplicar dados. |
| loop / functions / initialization | Textos obrigatórios, mesmo que vazios. A fonte permanece UTF-8, independentemente de `Option String Code`. |
| fps | Opcional, inteiro 0..1000. O combo usa 0/30/60/90/120; valores não oferecidos pelo combo usam 60 ao carregar, como no leitor anterior. System.FPS no código continua permitindo outras taxas. |
| watch | Lista opcional de expressões de texto; entradas vazias são ignoradas. Ausência mantém a lista atual/padrão da IDE. |
| breakpoints | Lista opcional de pares [documento, linha]. Documento 0=Loop, 1=Funções, 2=Inicialização; linha positiva, base 1. Duplicatas são normalizadas. Lista vazia é omitida no salvamento. |
| properties | Objeto opcional com `name` (até 80 caracteres quando informado), `role` (Função), `description` e `dependencies`. |
| layoutVersion | Versão das divisórias; 2 identifica a hierarquia atual. Estados de outras hierarquias usam as proporções verticais padrão. |
| horizontal / vertical / left | Estados Qt das divisórias em Base64. Um estado opcional inutilizável não descarta o texto do projeto. |

Campos adicionais desconhecidos são preservados no roundtrip, sem interferir na execução. Os campos conhecidos são gravados conforme o estado atual da IDE.

## Dependências

Cada item de `properties.dependencies` tem `kind` (`spi` ou `spx`), `name` (nome de arquivo sem caminho), `size` (bytes), `modified` (UTC, `YYYY-MM-DDTHH:MM:SSZ`) e `sha256` (64 dígitos hexadecimais). Um `.spx` também tem `binary` com a mesma informação para a DLL indicada por `Binary` no manifesto. A ordem é preservada por tipo e nomes repetidos são deduplicados sem distinguir maiúsculas e minúsculas.

A comparação usa SHA-256 do arquivo resolvido, inclusive quando data e tamanho coincidem. O limite é de **10.000.000 bytes por arquivo**, medido separadamente no manifesto e na DLL. Se um arquivo de uma dependência já registrada ultrapassar o limite ou não puder ser verificado, a IDE e o runtime avisam sem sobrescrever a impressão digital registrada. O Log também avisa quando o conteúdo difere. Dependências obrigatórias ausentes ou inválidas impedem Executar e Exportar. Veja [resolução e diretivas](PROJECT_CODE.md) e o [exemplo](../examples/Funcoes_Modulos/Dependencias_Projeto.spie).

## Leitura e salvamento

A leitura valida UTF-8, JSON, identificação, versão, textos e tipos das configurações antes de substituir textos, Watch, FPS ou breakpoints. Um erro de projeto não aplica somente parte do arquivo. A mensagem informa o motivo; erros de JSON incluem o byte de origem.

O arquivo completo pode ter até 4 MiB, limite que já existia no carregamento. O salvamento também respeita esse limite para não gerar um arquivo que a própria IDE não consiga reabrir. O limite de execução de 1 MiB por aba continua pertencendo ao interpretador.

A escrita usa QSaveFile, com arquivo temporário e commit atômico. Falha de escrita ou excesso de tamanho não substitui o arquivo anterior. Caminhos com espaços e caracteres Unicode são suportados.

Se a sessão automática inicial não puder ser lida, seu arquivo original é mantido. A IDE passa a salvar o trabalho numa sessão de recuperação com nome próprio e registra o caminho no Log, em vez de sobrescrever um arquivo inválido/de versão desconhecida.

## Configurações portáteis

- `data/session.spie`: recuperação automática dos textos, Watch, FPS, divisórias e breakpoints.
- `data/window.json`: posição, dimensões normais e preferência maximizada, versão própria 1. Não faz parte do projeto e não muda ao abrir outro .spie.
- Não são persistidos execução em andamento, valores do Runtime, pausa ativa, histórico dos filtros, medições ou estado temporário dos campos de snippets.
- O ZIP de distribuição mantém `data` vazia; não inclui sessão nem geometria pessoais.

## Exemplo mínimo válido

```json
{
  "format": "ScriptPIE",
  "version": 3,
  "initialization": "",
  "loop": "Static n As Long\nn++\n",
  "functions": "",
  "fps": 60,
  "watch": ["n"]
}
```
