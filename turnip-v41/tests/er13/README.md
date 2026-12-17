# ER13 experimental · Turnip A840

O código de produção desta experiência está em [86f8b50](https://github.com/erickmendes22/WinlatorComponents/commit/86f8b5093b3c9e1611b39a5528e7061247ad70dd).
A referência incremental é a ER12 da execução 60. A meta continua sendo 1 ms de GPU ativa em relação à ER8, com redução de esperas e preservação dos ganhos de CPU. O pacote Android permanece pendente.

## Mudanças

- Sombras D16 com duas amostragens de textura. Na ramificação em que a própria condição prova que o índice é diferente de zero, a escolha entre dois valores vira uma constante. A junção de fluxo usa um booleano. A comparação de transparência, a amostragem e o descarte são preservados. O código exclui shaders com saída de profundidade ou escrita de memória.
- G-buffer. O compilador adia a leitura de entradas nos casos com duas amostragens e ao menos três raízes quadradas recíprocas. A ordenação de produtores caros depende da latência pendente. Há um caminho específico para três amostragens com uma sequência de leituras vetoriais.
- A conversão de saída existente passa a abranger mais dois perfis. Quatro amostragens distintas exigem pelo menos seis condicionais antes da ligação. Shaders opacos com bindings adicionais até o índice 5 exigem três amostragens. Permanecem as restrições do pipeline para formatos normalizados, sem mistura ou mudança de precisão. VRS permanece desligado.
- Nenhum shader inteiro foi retirado. Os 50 pares D16 descartam fragmentos e um também grava profundidade. Os 252 pares do G-buffer têm três saídas de cor ativas. O teste de saídas verifica a contagem e a presença de descarte. A comparação visual ainda depende de imagens do jogo.

## Resultado sintético contra a ER12

| Grupo | Casos alterados | Instruções IR3 | Esperas SS + SY |
|---|---:|---:|---:|
| G-buffer ligado | 13 de 252 | 86.632 → 86.451 | 15.667 → 15.559 |
| Sombras D16 ligadas | 19 de 50 | 8.443 → 8.419 | 3.885 → 3.804 |
| G-buffer isolado | 9 de 205 | 68.859 → 68.688 | 12.907 → 12.777 |
| Sem cor isolado | 14 de 47 | 7.457 → 7.438 | 3.421 → 3.397 |

São somas estáticas por shader de fragmento, sem ponderação pelo número de fragmentos. Os dois conjuntos se sobrepõem. Em três pares e três módulos isolados o preâmbulo cresceu uma instrução. Em todos os casos a contagem principal e as esperas estimadas se mantiveram ou caíram, sem aumento de registradores, redução de ondas ou novos spills. Os VS permaneceram iguais à ER12 nas métricas coletadas. Frente à ER8 ainda há cinco pares com mais esperas e três módulos isolados com mais esperas. Nenhum aumentou a soma de instruções e esperas.

## Projeção e limites

O teste usa o compilador IR3 real com um layout simulado de recursos. O resultado em milissegundos depende de hipóteses. Os tempos do log agrupam vários estágios, tráfego e rasterização. O hardware pode esconder parte das esperas. O teste não registra quais variantes o jogo realmente selecionou.

Após cinco janelas de aquecimento, o relatório usa as 30 janelas seguintes da ER12. Associa apenas resolução, formatos e par VS/FS idênticos. Para permutações ambíguas vale o menor ganho. Cada rótulo recebe a fração poupada em instruções mais esperas, descontando aumentos no preâmbulo. As reduções de preâmbulo ficam sem crédito. Passes ausentes recebem zero, assim como a diferença entre submissões. Os totais por shader nunca se somam novamente aos rótulos.

Os rótulos associados cobrem em média 5,076 ms. Em 1,534 ms houve diferença no custo principal. Atribuir metade do tempo de cada passagem ao custo do FS dá 0,0233 ms incrementais, distribuídos em 0,0145 ms de G-buffer e 0,0088 ms de D16. Com exposição de 100% seriam 0,0465 ms. São cenários de sensibilidade, sem calibração para converter instruções em tempo.

Aplicando o mesmo cálculo estático aos pesos da ER8, com metade de exposição, a previsão da ER12 seria 0,564 ms e a da candidata 0,581 ms frente à ER8. Na comparação real anterior entre ER8 e ER12, em 27 pares de carga próxima, a média da GPU ativa caiu apenas 0,038 ms e a mediana das diferenças subiu 0,039 ms. Por isso a autorização da build deixa de aceitar o crédito antigo. O relatório mantém o resultado histórico em separado. A mudança na fila da ER12 permanece e o teste de CPU em Linux cobre apenas a liberação de registros. O custo de compilação, a fila no aparelho e o p99 do jogo continuam sem medição com a candidata.

## Reprodução no Linux

Use entradas privadas confiáveis e os três executáveis na ordem indicada. Para gerar o compilador da candidata, use a receita de host em build.sh ou o artefato offline da execução 62. O nome er11_ir3 é histórico. A referência ER8 é o executável da validação da ER8, e a anterior é o compilador da execução 60.

```sh
set -eu
T=turnip-v41
D=$T/tests/er13
python3 -B "$D/test_report.py"
python3 -B "$T/test_performance.py"
python3 -B "$T/validation/check.py"
"$ER13"
python3 -B "$T/validation/replay.py" "$CACHE" "$ER8" "$ER13" replay --previous "$ER12"
python3 -B "$T/validation/audit_io.py" "$CACHE" replay/pairs.csv
python3 -B "$D/report.py" "$CACHE" replay "$LOG12" > report.json
python3 -B "$D/sensitivity.py" "$CACHE" replay "$LOG8" "$LOG12"
python3 -B "$T/estimate.py"
```

Use o mesmo cache e as mesmas referências para reproduzir evidence.json. O campo de CPU permanece sem confirmação. A liberação requer evidência válida para o código atual. Os testes da fila seguem em [tests/er12](../er12/README.md).

## Experimentos descartados

A movimentação de entradas e ALU foi avaliada em 196 combinações nos cinco VS longos do G-buffer. Nenhuma melhorou o conjunto sem piorar alguma métrica. Juntar leituras adjacentes em uma operação vetorial piorou o custo combinado de um par do G-buffer e cinco pares de profundidade na variante direta. O experimento tampouco demonstra equivalência com acesso robusto em todos os limites de buffer. O arquivo adjacent_probe.h serve só para o compilador de teste e não integra o driver.

```sh
python3 -B "$D/vertex_probe.py" "$MESA_ER13" "$BUNDLE_ER13" "$CACHE"
```

O teste requer a árvore do Mesa com os patches aplicados e o arquivo ir3-static.tar.gz da mesma revisão. Use apenas um bundle de confiança, pois ele fornece código executável e opções de compilação. Os índices dos cinco pares se referem ao cache original ordenado.

## CPU de compilação

O comando abaixo compara as duas ferramentas oficiais do Actions nos pares que mudaram. O teste usa tempo de CPU dos processos filhos em Linux, uma rodada de aquecimento e oito rodadas alternadas. Cada chamada inclui as duas variantes da bancada, a leitura de SPIR-V e a ligação. O resultado não representa o tempo por quadro.

```sh
python3 -B "$D/compile_cpu.py" "$CACHE" replay "$ER12" "$ER13"
```

A [execução 62](https://github.com/erickmendes22/WinlatorComponents/actions/runs/50143690700) passou na validação e na compilação Linux. O SHA-256 de er11_ir3 é 40e35ef0a471231d9c8396ee7528dca704868ebc122c8a9aacb9f9cd5a51a9c8. Os contadores do binário oficial coincidiram com os do compilador local em todos os casos. O relatório gerado com o artefato coincidiu com evidence.json.
