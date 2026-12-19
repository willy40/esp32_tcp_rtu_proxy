import { AxiosPromise } from "axios";

import { AXIOS } from "../api/endpoints";
import { ChannelRunRequest, LightMqttSettings, LightState } from "./types";

export function readLightState(): AxiosPromise<LightState> {
  return AXIOS.get('/lightState');
}

export function updateLightState(lightState: LightState): AxiosPromise<LightState> {
  return AXIOS.post('/lightState', lightState);
}

export function runChannel(channelRequest: ChannelRunRequest): AxiosPromise<ChannelRunRequest> {
  return AXIOS.post('/channelRequest', channelRequest);
}
export function readBrokerSettings(): AxiosPromise<LightMqttSettings> {
  return AXIOS.get('/brokerSettings');
}

export function updateBrokerSettings(lightMqttSettings: LightMqttSettings): AxiosPromise<LightMqttSettings> {
  return AXIOS.post('/brokerSettings', lightMqttSettings);
}
