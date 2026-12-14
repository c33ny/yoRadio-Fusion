import logging
import voluptuous as vol
import json
import urllib.request
import asyncio

from homeassistant.components import mqtt, media_source
from homeassistant.components.media_player.browse_media import async_process_play_media_url
from homeassistant.const import CONF_NAME
from homeassistant.helpers import config_validation as cv

from homeassistant.components.media_player import (
    BrowseMedia,
    MediaPlayerEntity,
    MediaPlayerEntityFeature,
    MediaPlayerState,
    MediaPlayerEnqueue,
    MediaType,
)

VERSION = '0.9.553'

_LOGGER      = logging.getLogger(__name__)

SUPPORT_YORADIO = (
    MediaPlayerEntityFeature.PAUSE
    | MediaPlayerEntityFeature.PLAY
    | MediaPlayerEntityFeature.STOP
    | MediaPlayerEntityFeature.VOLUME_SET
    | MediaPlayerEntityFeature.VOLUME_STEP
    | MediaPlayerEntityFeature.TURN_OFF
    | MediaPlayerEntityFeature.TURN_ON

    | MediaPlayerEntityFeature.PREVIOUS_TRACK
    | MediaPlayerEntityFeature.NEXT_TRACK
    | MediaPlayerEntityFeature.SELECT_SOURCE
    | MediaPlayerEntityFeature.BROWSE_MEDIA
    | MediaPlayerEntityFeature.PLAY_MEDIA
)

DEFAULT_NAME = 'yoRadio'
CONF_MAX_VOLUME = 'max_volume'
CONF_ROOT_TOPIC = 'root_topic'

PLATFORM_SCHEMA = cv.PLATFORM_SCHEMA.extend({
  vol.Required(CONF_ROOT_TOPIC, default="yoradio"): cv.string,
  vol.Optional(CONF_NAME, default=DEFAULT_NAME): cv.string,
  vol.Optional(CONF_MAX_VOLUME, default='100'): cv.string
})


async def async_setup_platform(hass, config, async_add_entities, discovery_info=None):
  """Set up the yoRadio media player from configuration.yaml."""
  root_topic = config.get(CONF_ROOT_TOPIC)
  name = config.get(CONF_NAME)
  max_volume = int(config.get(CONF_MAX_VOLUME, 100))
  playlist = []
  api = yoradioApi(root_topic, hass, playlist)
  async_add_entities([yoradioDevice(name, max_volume, api)], True)

class yoradioApi():
  def __init__(self, root_topic, hass, playlist):
    self.hass = hass
    self.mqtt = mqtt
    self.root_topic = root_topic
    self.playlist = playlist
    self.playlisturl = ""

  async def set_command(self, command):
    # homeassistant.components.mqtt.async_publish(hass, topic, payload, qos, retain)
    # NOTE: the upstream code called self.mqtt.async_publish(topic, command)
    # without `hass` inside a bare try/except. That call always raises TypeError,
    # the except branch then runs the correct form — so it "worked" but logged a
    # traceback on every single button press. Do it right the first time.
    await self.mqtt.async_publish(self.hass, self.root_topic + '/command',
                                  command, qos=1, retain=False)

  async def set_volume(self, volume):
    # `volume` arrives as a float from round()/multiplied volume_level.
    # str(101.0) would publish "vol 101.0" and sscanf("vol %d") in the firmware
    # reads only 101 anyway, but the trailing ".0" makes the payload confusing
    # in MQTT logs and can trip other subscribers. Send an integer.
    command = "vol " + str(int(round(volume)))
    await self.mqtt.async_publish(self.hass, self.root_topic + '/command',
                                  command, qos=1, retain=False)

  def fetch_data(self):
    try:
      html = urllib.request.urlopen(self.playlisturl).read().decode("utf-8")
      return str(html)
    except Exception as e:
      _LOGGER.error(f"Unable to fetch playlist from {self.playlisturl}: " + str(e))
      return ""
        
  async def set_source(self, source):
    number = source.split('.')
    command = "play " + number[0]
    await self.mqtt.async_publish(self.hass, self.root_topic + '/command',
                                  command, qos=1, retain=False)

  async def set_browse_media(self, media_content_id):
    await self.mqtt.async_publish(self.hass, self.root_topic + '/command',
                                  media_content_id, qos=1, retain=False)

  async def load_playlist(self, msg):
    try:
      self.playlisturl = msg.payload
      file = await self.hass.async_add_executor_job(self.fetch_data)
    except Exception as e:          # upstream had `except uException` — a NameError
      _LOGGER.error(f"Error load_playlist from {self.playlisturl}: {e}")
    else:
      file = file.split('\n')
      counter = 1
      self.playlist.clear()
      for line in file:
        res = line.split('\t')
        if res[0] != "":
          station = str(counter) + '. ' + res[0]
          self.playlist.append(station)
          counter=counter+1

class yoradioDevice(MediaPlayerEntity):
  def __init__(self, name, max_volume, api):
    self._name = name
    self.api = api
    self._state = MediaPlayerState.OFF
    self._current_source = None
    self._media_title = ''
    self._track_artist = ''
    self._track_album_name = ''
    self._volume = 0
    self._max_volume = max_volume

  async def async_added_to_hass(self):
    await asyncio.sleep(5)
    await mqtt.async_subscribe(self.api.hass, self.api.root_topic+'/status', self.status_listener, 0, "utf-8")
    await mqtt.async_subscribe(self.api.hass, self.api.root_topic+'/playlist', self.playlist_listener, 0, "utf-8")
    await mqtt.async_subscribe(self.api.hass, self.api.root_topic+'/volume', self.volume_listener, 0, "utf-8")
    
  async def status_listener(self, msg):
    try:
      js = json.loads(msg.payload)
      self._media_title = js['title']
      self._track_artist = js['name']
      if js['on']==1:
        self._state = MediaPlayerState.PLAYING if js['status']==1 else MediaPlayerState.IDLE
      else:
        self._state = MediaPlayerState.PLAYING if js['status']==1 else MediaPlayerState.OFF
      self._current_source = str(js['station']) + '. ' + js['name']
      self.async_write_ha_state()
    except:
      pass

  async def playlist_listener(self, msg):
    await self.api.load_playlist(msg)
    self.async_write_ha_state()

  async def volume_listener(self, msg):
    # Firmware publishes 0..100. Older builds — and retained messages left behind
    # by them — can carry up to 254, which would make volume_level 2.54 and put
    # HA's slider out of range. Clamp before dividing.
    try:
      raw = int(msg.payload)
    except (TypeError, ValueError):
      return
    top = self._max_volume or 100
    raw = max(0, min(raw, top))
    self._volume = raw / top
    self.async_write_ha_state()

  @property
  def supported_features(self):
    return SUPPORT_YORADIO

  @property
  def name(self):
    return self._name

  @property
  def media_title(self):
    return self._media_title

  @property
  def media_artist(self):
    return self._track_artist

  @property
  def media_album_name(self):
    return self._track_album_name

  @property
  def state(self):
    return self._state

  @property
  def volume_level(self):
    return self._volume

  async def async_set_volume_level(self, volume):
    await self.api.set_volume(round(volume * self._max_volume,1))

  @property
  def source(self):
    return self._current_source

  @property
  def source_list(self):
    return self.api.playlist

  async def async_browse_media(
    self, media_content_type: str | None = None, media_content_id: str | None = None
  ) -> BrowseMedia:
    return await media_source.async_browse_media(
      self.hass,
      media_content_id,
    )

  async def async_play_media(
    self,
    media_type: str,
    media_id: str,
    enqueue: MediaPlayerEnqueue | None = None,
    announce: bool | None = None, **kwargs
  ) -> None:
    if media_source.is_media_source_id(media_id):
      media_type = MediaType.URL
      play_item = await media_source.async_resolve_media(self.hass, media_id, self.entity_id)
      media_id = async_process_play_media_url(self.hass, play_item.url)
    await self.api.set_browse_media(media_id)
    
  async def async_select_source(self, source):
    await self.api.set_source(source)
    self._current_source = source

  async def async_volume_up(self):
      newVol = float(self._volume) + 0.05
      await self.async_set_volume_level(newVol)
      self._volume = newVol

  async def async_volume_down(self):
      newVol = float(self._volume) - 0.05
      await self.async_set_volume_level(newVol)
      self._volume = newVol

  async def async_media_next_track(self):
      await self.api.set_command("next")

  async def async_media_previous_track(self):
      await self.api.set_command("prev")

  async def async_media_stop(self):
      await self.api.set_command("stop")
      self._state = MediaPlayerState.IDLE

  async def async_media_play(self):
      await self.api.set_command("start")
      self._state = MediaPlayerState.PLAYING

  async def async_media_pause(self):
      await self.api.set_command("stop")
      self._state = MediaPlayerState.IDLE
  
  async def async_turn_off(self):
      await self.api.set_command("turnoff")
      self._state = MediaPlayerState.OFF

  async def async_turn_on(self, **kwargs):
      await self.api.set_command("turnon")
      # `turnon` only resumes playback when smartstart==1; otherwise it just
      # wakes the screen. Report IDLE and let the status listener correct it.
      self._state = MediaPlayerState.IDLE
      
