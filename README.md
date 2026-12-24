# Patrimoine for Tessera

A read-only Home Assistant sensor becomes a compact tile. Tap it to open a full-width card with total value, change since the preceding recorded snapshot, a historical chart, asset allocation, and market-price change. Tap the chart's period to switch between all history and the last 30 days. Tap Hide to conceal private amounts in the card; the tile also has a separate privacy setting.

This beta supports the Tessera plugin API 0.27 and was designed against Tessera Screen Manager 0.4.116 (API 0.32). Firmware compilation and the physical screen still need verification.

## Install

1. Configure Home Assistant with a REST sensor for the private Patrimoine API. Store its authorization in Home Assistant secrets; do not put credentials in this repository.
2. In Tessera, add this plugin with its GitHub repository link. Add it to the desired screen and build.
3. In Layout, add the Patrimoine tile and select the sensor with the `groups`, `bourse`, and `history` attributes (usually `sensor.patrimoine_tessera`). It can be a 1x1 tile.
4. Save the layout and tap the tile.

The sensor state is the portfolio value in EUR. Expected attributes: `groups`, `bourse`, `history`, `updated_at`, `total_change_since_previous_snapshot`. The plugin does not make network requests or query the bank. It receives only the entity fields mapped in its manifest. The graph shows net portfolio value, including contributions; it is not investment return. Stock changes refer to quoted market prices since their previous close, not total account cash flow.

## Privacy

No URLs, tokens, bank details, or actual financial values are stored in this repository. Do not publish Home Assistant configuration or secrets. The screen may display private amounts; enable the tile privacy setting when appropriate.
