"""yoRadio custom component for Home Assistant.

The actual integration is configured via `platform: yoradio` under
`media_player:` in configuration.yaml, which loads media_player.py's
async_setup_platform directly. This module only needs to exist so the domain
registers cleanly (manifest.json declares the domain + its mqtt dependency).
"""

import logging

from homeassistant.core import HomeAssistant

_LOGGER = logging.getLogger(__name__)


async def async_setup(hass: HomeAssistant, config: dict) -> bool:
    """Set up the yoRadio component (no platform-level work needed here)."""
    return True
