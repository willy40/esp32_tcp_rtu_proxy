export interface Rs232Settings {
    baudRate: number;
    dataBits: number;
    stopBits: number;
    parity: number;
    chipId: number;
    enableGpio: number;
    flowControl: number;
    modbusMode: number;
}
