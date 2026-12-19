// Mock endpoint for GET /features
export function getFeaturesMock() {
  return Promise.resolve({
    data: {
      project: true,
      security: false,
      mqtt: true,
      ntp: true,
      ota: true,
      upload_firmware: true
    }
  });
}
