import { AxiosPromise } from 'axios';

import { Features } from '../types';
import { AXIOS } from './endpoints';
import { getFeaturesMock } from './mockFeatures';

export function readFeatures(): AxiosPromise<Features> {
  return AXIOS.get('/features');
}

// Symulacja GET /features
export function getFeatures() {
  return getFeaturesMock();
}
