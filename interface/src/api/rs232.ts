import { AxiosPromise } from 'axios';

import { Rs232Settings } from '../types';
import { AXIOS } from './endpoints';

export function readRs232Settings(): AxiosPromise<Rs232Settings> {
  return AXIOS.get('/rs232Settings');
}

export function updateRs232Settings(rs232Settings: Rs232Settings): AxiosPromise<Rs232Settings> {
  return AXIOS.post('/rs232Settings', rs232Settings);
}
