# Http — requisições assíncronas

`Http` é uma extensão nativa `SPX/1` (`Library/http.dll` + `Library/Http.spx`), carregada explicitamente via `#Library "Http.spx"` na Inicialização. Usa `Object Http Default` (instância padrão `Http` e instâncias independentes com `Dim ... As New Http`). O transporte usa WinHTTP nativo do Windows em threads assíncronas dedicadas (sem dependência de `Qt6::Network`), com TLS Schannel e o repositório de confiança do Windows. O runtime do script somente agenda e consulta as operações.

## API

| Membro | Contrato |
|---|---|
| `Send(Metodo As String, Url As String [, Corpo As String])` | Inicia em segundo plano. `GET`, `POST`, `PUT`, `PATCH`, `DELETE`, `HEAD` e `OPTIONS` usam o mesmo método; o transporte é escolhido para suportar também métodos de extensão, sem tabela fixa no BASIC. A URL pode incluir query string. |
| `SetHeader(Nome As String, Valor As String)` / `ClearHeaders()` | Configura cabeçalhos da próxima requisição, como `Accept`, `Content-Type`, `Authorization` e cabeçalhos específicos da API. `Send` captura a configuração no início. |
| `TimeoutMs` / `Cancel()` | Prazo total em milissegundos: de 1 a 600000, com padrão 30000. `Cancel` solicita cancelamento e retorna `True` quando havia uma requisição pendente; consulte `Done`. Ao parar o script, as requisições pendentes são canceladas sem bloquear o Loop. `Cancel()` não desfaz o que o servidor já recebeu. |
| `Busy` / `Done` | Uma requisição ativa por instância; outro `Send` em uma instância ocupada gera erro BASIC `52`. `Done` fica disponível até o próximo envio aceito. |
| `Status`, `ErrorCode`, `ErrorText` | `Status` é o código HTTP, ou `0` se nenhum chegou. `ErrorCode`: `0` nenhuma falha, `1` transporte, `2` timeout, `3` TLS, `4` cancelamento, `5` limite. `ErrorText` descreve a falha. `401`, `429` e `500` são respostas HTTP, com cabeçalhos e corpo disponíveis quando recebidos por inteiro. |
| `ResponseText`, `GetResponseHeader(Nome As String)` | Texto decodificado e acesso aos cabeçalhos da resposta, sem distinção de caixa no nome. Sirva-se de `Retry-After`, `Location` e `x-request-id` quando enviados pelo servidor. |

O corpo `String` sai em UTF-8, independentemente da representação interna do BASIC. `ResponseText` usa a codificação da resposta e trata JSON em UTF-8. `SendBytes` e acesso à resposta como `Byte()` são a extensão para trabalhar com bytes exatos. Limites: 1 MiB por corpo, 16 KiB de cabeçalhos e até 16 requisições pendentes no serviço. O texto convertido ainda respeita o limite normal de `String`. Cabeçalhos enviados são ASCII, e os de enquadramento, como `Content-Length` e `Transfer-Encoding`, são gerados pelo transporte. A URL deve ser absoluta, sem credenciais nem fragmento. Para valores da query, use codificação percent-encoded quando necessário. Certificados HTTPS são verificados. Redirecionamentos ficam visíveis ao script; não há repetição no nível do objeto nem compartilhamento automático de cookies. Cabeçalhos com credenciais não entram em logs nem no Watch do objeto.

## Exemplo de referência: OpenAI Responses API

O exemplo supõe que `ChaveApi` e `Modelo` foram fornecidos na configuração da execução, fora do `.spie` distribuído.

```vb
// Inicialização
#Library "Http.spx"
Public Cliente As New Http
Dim Pedido As New Json
Pedido.SetString("model", Modelo)
Pedido.SetString("input", "Responda em uma frase.")
Cliente.TimeoutMs = 30000
Cliente.SetHeader("Authorization", "Bearer " & ChaveApi)
Cliente.SetHeader("Content-Type", "application/json")
Cliente.Send("POST", "https://api.openai.com/v1/responses", Pedido.Stringify())

// Loop
Static Tratada As Boolean
If Cliente.Done And Not Tratada Then
    Tratada = True
    If Cliente.ErrorCode <> 0 Then
        Debug.Print(Cliente.ErrorText)
    ElseIf Cliente.Status >= 200 And Cliente.Status < 300 Then
        Dim Resposta As New Json
        Resposta.Parse(Cliente.ResponseText)
        Debug.Print(Resposta.GetString("id"))
    Else
        Debug.Print(Cliente.Status)
    End If
End If
```

A resposta REST da [OpenAI](https://developers.openai.com/api/reference/resources/responses/methods/create) traz o conteúdo em itens aninhados de `output`; para usá-lo com facilidade, estender `Json` com acesso a nós e arrays por índice. SSE (`stream: true`) é uma etapa posterior: o Loop lê eventos à medida que chegarem.

Para Mercado Bitcoin e serviços semelhantes, os critérios iniciais são consultar dados de mercado e transportar corretamente tokens, parâmetros e respostas JSON. Valide com um endpoint público e um servidor local de teste; não use operações financeiras como teste de transporte. Para APIs que exigem assinatura da aplicação, acrescente hash/HMAC depois como utilitários que trabalham sobre os bytes exatos do corpo, sem vincular `Http` a um provedor específico.

## Casos de aceitação

- `PUT` e `PATCH` entregam corpo e método intactos, `DELETE` aceita o corpo quando fornecido e `HEAD`/`204` não confundem corpo vazio com falha.
- Texto Unicode via UTF-8, query string e cabeçalhos personalizados sobrevivem ao round-trip.
- Respostas `401`, `429` e `500` preservam status, cabeçalhos e corpo; timeout, erro de certificado e cancelamento aparecem como falhas de transporte.
- Uma resposta lenta não interrompe os ciclos. Duas instâncias podem trabalhar em paralelo e não compartilham cabeçalhos nem resultados.
